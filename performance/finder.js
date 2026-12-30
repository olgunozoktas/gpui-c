import { connectControls } from "../ui-kit/modules/agent.js?v=85807da924480b2636bd35b7";

const finder = document.getElementById("report-finder");
const input = document.getElementById("report-search");
const list = document.getElementById("report-results");
const status = document.getElementById("report-status");
const share = document.getElementById("report-share");
const manual = document.getElementById("report-url");
const bar = document.getElementById("perf-tabs");
const normalize = text => text.toLowerCase().replace(/[^a-z0-9]+/g, " ").trim();
// Both comparison figures contain several workloads under a single title.
const comparisons = {
  desktop: "Zed GPUI · Rendering, window timing, text and memory",
  upstream: "Zed GPUI · Scrolling, editor hover and dashboard CPU time"
};
const index = [];
const panels = Array.from(document.querySelectorAll(".perf-panel"));
const reports = new Map(panels.map(panel => [panel, []]));
for (const target of document.querySelectorAll(".perf-panel h2[id], #desktop, #upstream")) {
  const panel = target.closest(".perf-panel");
  const topic = document.getElementById(panel.getAttribute("aria-labelledby")).textContent;
  const title = Object.hasOwn(comparisons, target.id) ? comparisons[target.id] : target.textContent.trim();
  const workloads = Array.from(target.querySelectorAll(".plot-name"), el => el.textContent);
  const terms = normalize([topic, target.id, title, ...workloads,
    target.id === "desktop" ? "Linux Vulkan X11 latency software offscreen" : "",
    topic === "WebAssembly" ? "WASM" : ""].join(" "));
  const report = {target, topic, title, terms};
  index.push(report);
  reports.get(panel).push(report);
}
input.placeholder = "Search " + index.length + " reports";

let reset, revision = 0;
function dismiss() {
  ++revision;
  clearTimeout(reset);
  status.removeAttribute("data-copied");
  status.textContent = "";
  list.hidden = manual.hidden = true;
  list.replaceChildren();
  input.value = "";
  input.dispatchEvent(new Event("change", {bubbles:true}));
}

function search() {
  ++revision;
  clearTimeout(reset);
  status.removeAttribute("data-copied");
  manual.hidden = true;
  const query = normalize(input.value);
  if (!query) {
    list.replaceChildren();
    list.hidden = true;
    status.textContent = "";
    return;
  }
  const words = query.split(" ");
  const matches = index.filter(item => words.every(word => item.terms.includes(word)));
  const first = matches.findIndex(item => normalize(item.target.id) === query);
  if (first > 0) matches.unshift(matches.splice(first, 1)[0]);
  const fragment = document.createDocumentFragment();
  for (const item of matches) {
    const link = document.createElement("a");
    link.href = "#" + item.target.id;
    link.dataset.gpuiId = "report-hit-" + item.target.id;
    const topic = document.createElement("span");
    topic.textContent = item.topic;
    link.append(topic, item.title);
    fragment.append(link);
  }
  list.replaceChildren(fragment);
  list.hidden = !matches.length;
  status.textContent = matches.length ? matches.length + (matches.length === 1 ? " match" : " matches") :
    "No matches. Try a different word.";
}

input.addEventListener("input", search);
finder.addEventListener("keydown", e => {
  if (e.isComposing || e.ctrlKey || e.metaKey || e.altKey || e.shiftKey) return;
  if (e.key === "Escape") {
    e.preventDefault();
    dismiss();
    input.focus();
  } else if (e.target === input && e.key === "Enter") {
    e.preventDefault();
    list.firstElementChild?.click();
  } else if (list.childElementCount && (e.target === input || list.contains(e.target))) {
    if (e.key === "ArrowDown" || e.key === "ArrowUp") {
      e.preventDefault();
      const next = e.key === "ArrowDown";
      const item = e.target === input ? (next ? list.firstElementChild : list.lastElementChild)
        : (next ? e.target.nextElementSibling : e.target.previousElementSibling);
      (item || input).focus();
    }
  }
});
list.addEventListener("click", event => {
  const link = event.target.closest("a");
  if (!link || bar.getAttribute("role") !== "tablist" || event.ctrlKey || event.metaKey || event.altKey || event.shiftKey) return;
  event.preventDefault();
  const id = link.hash.slice(1);
  dismiss();
  bar.dispatchEvent(new CustomEvent("gpui-report", {detail:id}));
});
document.addEventListener("pointerdown", e => {
  if (!finder.contains(e.target) && (input.value || status.textContent)) dismiss();
});
finder.addEventListener("focusout", e => {
  if (e.relatedTarget && !finder.contains(e.relatedTarget)) dismiss();
});
window.addEventListener("hashchange", dismiss);
// Measure on demand. Only the active panel participates, and each lookup
// uses the current geometry so expanded details and resizes need no cache.
function readingTarget() {
  // Ignore temporary result counts and manual copy feedback.
  const line = share.getBoundingClientRect().bottom + 42;
  const panel = panels.find(p => !p.hidden && p.getBoundingClientRect().bottom > line)
    || panels.find(p => !p.hidden);
  const items = reports.get(panel);
  const last = items.at(-1);
  // Short final sections can never reach the sticky toolbar.
  if (last && scrollY + innerHeight >= document.documentElement.scrollHeight - 1 &&
      last.target.getBoundingClientRect().top < innerHeight) {
    // Multiple short reports may share the same clamped scroll position.
    // Keep an explicitly selected heading if it too cannot reach the line.
    const chosen = items.find(item => item.target.id === location.hash.slice(1));
    if (chosen && chosen.target.getBoundingClientRect().top >= line - 16) return chosen;
    return last;
  }
  let lo = 0, hi = items.length;
  while (lo < hi) {
    const mid = Math.floor((lo + hi) / 2);
    if (items[mid].target.getBoundingClientRect().top <= line) lo = mid + 1;
    else hi = mid;
  }
  if (lo) return items[lo - 1];
  const target = panel.querySelector(".perf-intro");
  return {target, title:target.querySelector("h2").textContent};
}

share.addEventListener("click", async () => {
  const {target, title} = readingTarget();
  dismiss();
  const token = revision;
  const url = new URL(location.href);
  const variant = url.searchParams.get("variant");
  url.search = "";
  url.hash = target.id;
  if (variant === "scalar" || variant === "auto") url.searchParams.set("variant", variant);
  try {
    await navigator.clipboard.writeText(url.href);
    if (token !== revision) return;
    status.dataset.copied = target.id;
    status.textContent = "Link copied · " + title;
    reset = setTimeout(dismiss, 3200);
  } catch {
    if (token !== revision) return;
    manual.value = url.href;
    manual.hidden = false;
    manual.select();
    status.textContent = "Copy the selected link · " + title;
  }
});
connectControls(finder);
finder.hidden = false;
