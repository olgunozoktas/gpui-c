import { connectControls, controlAvailability } from "../ui-kit/modules/agent.js?v=77c2a9074bcdbf2d1fadafaa";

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
  const report = {target, topic, title, terms, key:normalize(target.id), link:null};
  index.push(report);
  reports.get(panel).push(report);
}
const compact = matchMedia("(max-width: 400px)");
function hint() {
  input.placeholder = compact.matches ? "Find report" : "Search " + index.length + " reports";
}
compact.addEventListener("change", hint);
hint();

let reset, revision = 0;
let rendered = [];
function linkFor(item) {
  if (item.link) return item.link;
  const link = document.createElement("a");
  link.href = "#" + item.target.id;
  link.dataset.gpuiId = "report-hit-" + item.target.id;
  const topic = document.createElement("span");
  topic.textContent = item.topic;
  link.append(topic, item.title);
  // A retained reference to a detached anchor can still change location.
  link.addEventListener("click", event => {
    if (!link.isConnected || link.parentNode !== list || list.hidden) event.preventDefault();
  });
  return item.link = link;
}

function alignToolbar() {
  if (innerHeight <= 720 && finder.getBoundingClientRect().top > parseFloat(getComputedStyle(finder).top) + 1)
    finder.scrollIntoView({block:"start", behavior:"instant"});
}
function fitResults() {
  if (list.hidden) return;
  alignToolbar();
  if (list.contains(document.activeElement)) {
    document.activeElement.scrollIntoView({block:"nearest", behavior:"instant"});
  }
}
window.addEventListener("resize", fitResults);

function render(matches) {
  if (matches.length === rendered.length && matches.every((item, i) => item === rendered[i])) return;
  const opening = !rendered.length;
  // Reset before mutations so Enter's target stays visible on a new result set.
  if (!opening && matches.length) list.scrollTop = 0;
  if (list.contains(document.activeElement)) input.focus({preventScroll:true});
  if (!matches.length || opening) {
    list.replaceChildren(...matches.map(linkFor));
  } else {
    // Preserve common rows in document order, including moves for exact IDs.
    const wanted = new Set(matches);
    for (const item of rendered) if (!wanted.has(item)) item.link.remove();
    let cursor = list.firstElementChild;
    for (const item of matches) {
      const link = linkFor(item);
      if (link === cursor) cursor = cursor.nextElementSibling;
      else list.insertBefore(link, cursor);
    }
  }
  rendered = matches;
  list.hidden = !matches.length;
  if (matches.length) {
    controls.refresh();
    if (opening) fitResults();
  }
}

function setStatus(message) {
  if (message !== status.textContent) status.textContent = message;
}

function dismiss() {
  closeSaved();
  ++revision;
  clearTimeout(reset);
  status.removeAttribute("data-copied");
  status.textContent = "";
  manual.hidden = true;
  render([]);
  input.value = "";
  input.dispatchEvent(new Event("change", {bubbles:true}));
}

function search() {
  closeSaved();
  ++revision;
  clearTimeout(reset);
  status.removeAttribute("data-copied");
  if (!manual.hidden) manual.hidden = true;
  const query = normalize(input.value);
  if (!query) {
    setStatus("");
    render([]);
    return;
  }
  const words = query.split(" ");
  const matches = index.filter(item => words.every(word => item.terms.includes(word)));
  const first = matches.findIndex(item => item.key === query);
  if (first > 0) matches.unshift(matches.splice(first, 1)[0]);
  setStatus(matches.length ? matches.length + (matches.length === 1 ? " match" : " matches") :
    "No matches. Try a different word.");
  render(matches);
}

input.addEventListener("input", search);
finder.addEventListener("keydown", e => {
  if (e.defaultPrevented || e.isComposing || e.ctrlKey || e.metaKey || e.altKey || e.shiftKey) return;
  if (e.key === "Escape") {
    e.preventDefault();
    const focus = panel.hidden ? input : savedButton;
    dismiss();
    focus.focus();
  } else if (e.target === input && e.key === "Enter") {
    e.preventDefault();
    list.firstElementChild?.click();
  } else if (list.childElementCount && (e.target === input || list.contains(e.target))) {
    if (list.contains(e.target) && (e.key === "Home" || e.key === "End")) {
      e.preventDefault();
      (e.key === "Home" ? list.firstElementChild : list.lastElementChild).focus();
    } else if (e.key === "ArrowDown" || e.key === "ArrowUp") {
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
  if (event.defaultPrevented || !link || bar.getAttribute("role") !== "tablist" || event.ctrlKey || event.metaKey || event.altKey || event.shiftKey) return;
  event.preventDefault();
  const id = link.hash.slice(1);
  dismiss();
  bar.dispatchEvent(new CustomEvent("gpui-report", {detail:id}));
});
document.addEventListener("pointerdown", e => {
  if (!finder.contains(e.target) && (!panel.hidden || input.value || status.textContent)) dismiss();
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
// Save only catalog IDs. Never persist the query, the page URL or live results.
const savedButton = document.getElementById("report-saved");
const panel = document.getElementById("saved-panel");
const toggle = document.getElementById("save-current");
const savedList = document.getElementById("saved-list");
const count = document.getElementById("saved-count");
const note = document.getElementById("saved-note");
const capacity = document.getElementById("saved-capacity");
const storageKey = "gpui-c.saved-reports.v1";
const limit = 12;
const catalog = new Map(index.map(item => [item.target.id, item]));
for (const section of panels) {
  const target = section.querySelector(".perf-intro");
  if (target.id === "bench-live") continue;
  const topic = document.getElementById(section.getAttribute("aria-labelledby")).textContent;
  catalog.set(target.id, {target, topic, title:target.querySelector("h2").textContent});
}
let saved = [], current, temporary = false, dirty = true, shown;
function readSaved() {
  if (temporary) return;
  let raw;
  try { raw = localStorage.getItem(storageKey); }
  catch {
    temporary = dirty = true;
    return;
  }
  let ids;
  try { ids = raw && raw.length <= 2048 ? JSON.parse(raw) : []; } catch { ids = []; }
  const next = Array.isArray(ids) ? [...new Set(ids.filter(id => catalog.has(id)))].slice(0, limit) : [];
  if (next.length === saved.length && next.every((id, i) => saved[i] === id)) return;
  saved = next;
  if (panel.hidden) dropMissingRows();
  dirty = true;
  updateCount();
}
let lastCount;
function updateCount() {
  if (lastCount === saved.length) return;
  lastCount = saved.length;
  count.textContent = saved.length;
  savedButton.setAttribute("aria-label", "Saved reports, " + saved.length);
  savedButton.toggleAttribute("data-filled", !!saved.length);
  capacity.textContent = saved.length + " / " + limit;
}
function closeSaved() {
  if (panel.hidden) return;
  panel.hidden = true;
  savedButton.setAttribute("aria-expanded", "false");
  controls.refreshSubtree(savedButton);
}
// A retained DOM subtree can still dispatch clicks after leaving the toolbar.
function ownsSaved() {
  return finder.isConnected && savedButton.parentNode === finder &&
    panel.parentNode === finder && savedList.parentNode === panel && toggle.parentNode === panel;
}
function activeSavedControl(el, id, action = "activate") {
  return el.dataset.gpuiId === id && el.dataset.gpuiAction === action &&
    controlAvailability(el)?.disabled === false;
}
function savedRow(id) {
  const item = catalog.get(id);
  const row = document.createElement("div");
  const link = document.createElement("a");
  link.href = "#" + id;
  link.dataset.gpuiId = "saved-link-" + id;
  const topic = document.createElement("span");
  topic.textContent = item.topic;
  link.append(topic, item.title);
  const valid = (control, action) => !panel.hidden && ownsSaved() && savedRows.get(id) === row &&
    row.parentNode === savedList && control.parentNode === row &&
    activeSavedControl(control, "saved-" + action + "-" + id, action === "link" ? "navigate" : "activate");
  link.addEventListener("click", e => {
    if (!valid(link, "link") || link.getAttribute("href") !== "#" + id) return e.preventDefault();
    if (e.defaultPrevented || e.ctrlKey || e.metaKey || e.altKey || e.shiftKey) return;
    if (bar.getAttribute("role") !== "tablist") return;
    e.preventDefault();
    dismiss();
    bar.dispatchEvent(new CustomEvent("gpui-report", {detail:id}));
  });
  const remove = document.createElement("button");
  remove.type = "button";
  remove.dataset.gpuiId = "saved-remove-" + id;
  remove.setAttribute("aria-label", "Remove " + item.title);
  remove.title = "Remove from saved reports";
  remove.textContent = "×";
  remove.addEventListener("click", () => {
    if (!valid(remove, "remove")) return;
    const position = saved.indexOf(id);
    changeSaved(id);
    const neighbor = savedList.children[Math.min(position, saved.length - 1)];
    focusSaved(neighbor?.lastElementChild || (toggle.disabled ? savedButton : toggle));
  });
  row.append(link, remove);
  return row;
}
// Keep each handle only for the lifetime of its saved ID, including while closed.
const savedRows = new Map();
function dropMissingRows() {
  for (const [id, row] of savedRows) {
    if (!saved.includes(id)) {
      savedRows.delete(id);
      row.remove();
    }
  }
}
function reconcileRows() {
  dropMissingRows();
  const fresh = [];
  const rows = saved.map(id => {
    let row = savedRows.get(id);
    if (!row) {
      row = savedRow(id);
      savedRows.set(id, row);
      fresh.push(row);
    }
    return row;
  });
  if (fresh.length === rows.length) {
    savedList.append(...rows);
  } else {
    // Moving a focused node with insertBefore blurs it. Move its siblings instead.
    const pivot = rows.indexOf(document.activeElement?.parentElement);
    let prev = pivot < 0 ? null : rows[pivot];
    for (let i = pivot + 1; i < rows.length; ++i) {
      const next = prev ? prev.nextElementSibling : savedList.firstElementChild;
      if (next !== rows[i]) savedList.insertBefore(rows[i], next);
      prev = rows[i];
    }
    for (let i = pivot - 1; i >= 0; --i) {
      if (rows[i].nextElementSibling !== rows[i + 1])
        savedList.insertBefore(rows[i], rows[i + 1]);
    }
  }
  return fresh;
}
function focusSaved(target) {
  target.focus({preventScroll:true});
  if (panel.contains(target)) target.scrollIntoView({block:"nearest", behavior:"instant"});
}
function showSaved(firstOpen = false) {
  if (!dirty && shown === current) return;
  shown = current;
  const pinned = saved.includes(current);
  const full = saved.length === limit && !pinned;
  const disabled = !current || full;
  const changed = toggle.disabled !== disabled || toggle.getAttribute("aria-pressed") !== String(pinned);
  if (toggle.disabled !== disabled) toggle.disabled = disabled;
  if (toggle.getAttribute("aria-pressed") !== String(pinned)) toggle.setAttribute("aria-pressed", String(pinned));
  const label = !current ? "Run locally" : pinned ? "Remove selection" :
    full ? "Remove a report to make room" : "+ Save selection";
  const title = current ? catalog.get(current).title : "Choose a recorded measurement to save it.";
  // Keep the text nodes intact on unrelated edits and cross-tab reorders.
  if (toggle.firstElementChild.textContent !== label) toggle.firstElementChild.textContent = label;
  if (toggle.lastElementChild.textContent !== title) toggle.lastElementChild.textContent = title;
  const fresh = dirty ? reconcileRows() : [];
  dirty = false;
  for (const [id, row] of savedRows) {
    const link = row.firstElementChild;
    if ((id === current) === link.hasAttribute("aria-current")) continue;
    if (id === current) link.setAttribute("aria-current", "location");
    else link.removeAttribute("aria-current");
    if (!fresh.includes(row)) controls.refreshSubtree(link);
  }
  const message = temporary ? "Storage unavailable. Changes last until this page closes." :
    saved.length ? "Saved in this browser." : "Save reports from different topics to compare them here.";
  if (note.textContent !== message) note.textContent = message;
  // First opening publishes the completed controls together, after aria-expanded.
  if (firstOpen) return;
  if (changed) controls.refreshSubtree(toggle);
  if (fresh.length && fresh.length === saved.length) controls.refreshSubtree(savedList);
  else for (const row of fresh) controls.refreshSubtree(row);
}
function changeSaved(id) {
  if (saved.includes(id)) saved.splice(saved.indexOf(id), 1);
  else if (saved.length < limit) saved.push(id);
  else return;
  // Never overwrite a different tab with a private, unsynchronized list.
  if (!temporary) {
    try { localStorage.setItem(storageKey, JSON.stringify(saved)); }
    catch { temporary = true; }
  }
  dirty = true;
  updateCount();
  showSaved();
}
function restoreSaved() {
  readSaved();
  if (!panel.hidden && dirty) {
    const focused = document.activeElement;
    const position = Array.prototype.indexOf.call(savedList.children, focused?.parentElement);
    showSaved();
    if (position >= 0) {
      const row = savedList.children[Math.min(position, saved.length - 1)];
      const replacement = focused.localName === "a" ? row?.firstElementChild : row?.lastElementChild;
      focusSaved(focused.isConnected ? focused : replacement || (toggle.disabled ? savedButton : toggle));
    } else if (focused === toggle && toggle.disabled) savedButton.focus();
  }
}
readSaved();
updateCount();
window.addEventListener("storage", e => {
  if (e.key === storageKey || e.key === null) restoreSaved();
});
window.addEventListener("pageshow", e => { if (e.persisted) restoreSaved(); });
savedButton.addEventListener("click", () => {
  if (!ownsSaved() || !activeSavedControl(savedButton, "report-saved")) return;
  if (!panel.hidden) return closeSaved();
  // Invalidate a pending clipboard promise even before its status appears.
  if (input.value || status.textContent || !manual.hidden) dismiss();
  else ++revision;
  // Freeze the displayed selection while the user browses the list.
  const id = readingTarget().target.id;
  current = catalog.has(id) ? id : null;
  const firstOpen = shown === undefined;
  showSaved(firstOpen);
  savedButton.setAttribute("aria-expanded", "true");
  // One scan also drains queued insertion records for the new controls.
  if (firstOpen) controls.refresh();
  else controls.refreshSubtree(savedButton);
  panel.hidden = false;
  // A new scroller already starts at zero. Avoid forcing layout on first use.
  if (!firstOpen) panel.scrollTop = 0;
  alignToolbar();
});
toggle.addEventListener("click", () => {
  if (current && ownsSaved() && activeSavedControl(toggle, "save-current")) changeSaved(current);
});
finder.addEventListener("focusin", e => {
  if (e.target !== savedButton && !panel.contains(e.target)) closeSaved();
});
const controls = connectControls(finder);
finder.hidden = false;

// Upgrade the generated select only where the performance finder loaded.
// Keep the topic's exact heading order and route through the common navigator.
function measurementPicker(select) {
  const host = select.parentElement;
  const field = document.createElement("div");
  field.className = "measure-field";
  const box = document.createElement("input");
  box.id = select.id;
  box.type = "text";
  box.role = "combobox";
  box.placeholder = select.options[0].text;
  box.autocomplete = "off";
  box.spellcheck = false;
  box.maxLength = 100;
  box.dataset.gpuiId = select.dataset.gpuiId;
  box.setAttribute("aria-expanded", "false");
  box.setAttribute("aria-autocomplete", "list");
  const popup = document.createElement("div");
  popup.className = "measure-popup";
  popup.hidden = true;
  const choices = document.createElement("div");
  choices.id = box.id + "-list";
  choices.role = "listbox";
  choices.setAttribute("aria-label", "Measurements");
  box.setAttribute("aria-controls", choices.id);
  const summary = document.createElement("div");
  summary.role = "status";
  summary.dataset.gpuiId = box.dataset.gpuiId + "-status";
  summary.dataset.gpuiComponent = "status";
  popup.append(choices, summary);
  field.append(finder.querySelector("label svg").cloneNode(true), box, popup);
  host.dataset.gpuiScope = box.id;
  host.dataset.gpuiComponent = "combobox";
  select.replaceWith(field);
  const binding = connectControls(host);
  const items = Array.from(select.options).slice(1).map(option => ({
    id:option.value, title:option.text, terms:normalize(option.value + " " + option.text)
  }));
  let rows = [], all = [], active = -1, composing = false, promoted = null;
  function positionMenu() {
    if (popup.hidden) return;
    const sticky = getComputedStyle(finder).position === "sticky";
    const top = document.querySelector(".topbar").offsetHeight + (sticky ? finder.offsetHeight : 0) + 10;
    const rect = box.getBoundingClientRect();
    const viewport = window.visualViewport;
    const height = viewport?.height || innerHeight;
    const offset = viewport?.offsetTop || 0;
    const room = height - top - rect.height - 64;
    choices.style.maxHeight = Math.min(310, Math.max(48, room)) + "px";
    if (rect.top < offset + top || rect.bottom + 374 > offset + height)
      window.scrollBy({top:rect.top - top - offset, behavior:"instant"});
    if (active >= 0) reveal(rows[active]);
  }
  function reveal(row) {
    if (row.offsetTop < choices.scrollTop) choices.scrollTop = row.offsetTop;
    else if (row.offsetTop + row.offsetHeight > choices.scrollTop + choices.clientHeight)
      choices.scrollTop = row.offsetTop + row.offsetHeight - choices.clientHeight;
  }
  function highlight(next) {
    if (active >= 0) {
      rows[active].setAttribute("aria-selected", "false");
      binding.refreshSubtree(rows[active]);
    }
    active = next;
    if (active < 0) return box.removeAttribute("aria-activedescendant");
    const row = rows[active];
    row.setAttribute("aria-selected", "true");
    box.setAttribute("aria-activedescendant", row.id);
    binding.refreshSubtree(row);
    if (next === 0) choices.scrollTop = 0;
    else reveal(row);
  }
  function close() {
    composing = false;
    if (popup.hidden && !box.value) return;
    popup.hidden = true;
    box.setAttribute("aria-expanded", "false");
    box.removeAttribute("aria-activedescendant");
    box.value = "";
    active = -1;
    rows = all = [];
    promoted = null;
    choices.replaceChildren();
    binding.refreshSubtree(box);
  }
  function makeRow(item) {
    const row = document.createElement("div");
    row.id = "bench-option-" + item.id;
    row.role = "option";
    row.tabIndex = -1;
    row.dataset.gpuiId = row.id;
    row.dataset.gpuiAction = "select";
    row.setAttribute("aria-selected", "false");
    row.textContent = item.title;
    return row;
  }
  function show(last = false) {
    const query = normalize(box.value);
    const words = query.split(" ");
    const opening = popup.hidden;
    if (opening) {
      all = items.map(makeRow);
      choices.replaceChildren(...all);
      binding.refreshSubtree(choices);
    }
    highlight(-1);
    if (promoted) {
      choices.insertBefore(promoted, all[all.indexOf(promoted) + 1] || null);
      promoted = null;
    }
    rows = all.filter((row, i) => {
      const matches = !query || words.every(word => items[i].terms.includes(word));
      if (row.hidden === matches) row.hidden = !matches;
      if (matches && query && normalize(items[i].id) === query) promoted = row;
      return matches;
    });
    if (promoted && promoted !== rows[0]) {
      choices.prepend(promoted);
      rows.unshift(rows.splice(rows.indexOf(promoted), 1)[0]);
    } else promoted = null;
    summary.textContent = rows.length ? rows.length + (rows.length === 1 ? " measurement" : " measurements") :
      "No matches. Try another search.";
    popup.hidden = false;
    box.setAttribute("aria-expanded", "true");
    binding.refreshSubtree(box);
    highlight(rows.length && !last ? 0 : rows.length - 1);
    if (opening) positionMenu();
  }
  function choose(row) {
    if (popup.hidden || !row || row.parentNode !== choices || !rows.includes(row) ||
        host.closest(".perf-panel").hidden || box.disabled || composing) return;
    const id = items[all.indexOf(row)].id;
    close();
    bar.dispatchEvent(new CustomEvent("gpui-report", {detail:id}));
  }
  box.addEventListener("click", () => { if (popup.hidden && !composing) show(); });
  box.addEventListener("compositionstart", () => { composing = true; });
  box.addEventListener("compositionend", () => {
    composing = false;
    if (document.activeElement === box) show();
  });
  box.addEventListener("input", e => { if (!composing && !e.isComposing) show(); });
  box.addEventListener("keydown", e => {
    if (e.defaultPrevented || e.isComposing || composing || e.ctrlKey || e.metaKey || e.shiftKey) return;
    if (e.key === "Escape" && !popup.hidden) {
      e.preventDefault();
      close();
    } else if (e.key === "Enter") {
      e.preventDefault();
      if (popup.hidden) show();
      else choose(rows[active]);
    } else if (e.key === "ArrowDown" || e.key === "ArrowUp") {
      e.preventDefault();
      const up = e.key === "ArrowUp";
      if (popup.hidden) show(up);
      else if (rows.length) highlight((active + (up ? -1 : 1) + rows.length) % rows.length);
    }
  });
  choices.addEventListener("mousedown", e => e.preventDefault());
  choices.addEventListener("click", e => choose(e.target));
  document.addEventListener("pointerdown", e => { if (!host.contains(e.target)) close(); });
  window.addEventListener("resize", positionMenu);
  window.visualViewport?.addEventListener("resize", positionMenu);
  box.addEventListener("blur", close);
  window.addEventListener("hashchange", close);
}
for (const select of document.querySelectorAll(".report-jump select")) measurementPicker(select);
