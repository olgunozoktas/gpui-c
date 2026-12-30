import {connectControls} from "./modules/agent.js?v=77c2a9074bcdbf2d1fadafaa";

const byId = id => document.getElementById(id);
const menu = byId("menu");
const sidebar = byId("sidebar");
const finder = byId("finder");
const query = finder.querySelector("input");
const results = Array.from(finder.querySelectorAll("a"));
const status = finder.querySelector('[role="status"]');
const labels = results.map(link => ({
  title: link.querySelector("span").textContent.toLowerCase(),
  full: link.textContent.toLowerCase()
}));
let matches = results;
const preview = byId("preview");

const compact = matchMedia("(max-width:950px)");
const dismiss = byId("dismiss-menu");
const current = sidebar.querySelector('a[aria-current="page"]') || sidebar.querySelector("a");
connectControls(dismiss);

function navigation(open) {
  if (sidebar.classList.contains("expanded") === open) return;
  menu.setAttribute("aria-expanded", String(open));
  sidebar.classList.toggle("expanded", open);
  dismiss.hidden = !open;
}
function closeMenu() {
  navigation(false);
  menu.focus({preventScroll:true});
}
menu.addEventListener("click", () => {
  if (!compact.matches || finder.open) return;
  if (sidebar.classList.contains("expanded")) return closeMenu();
  navigation(true);
  current.focus({preventScroll:true});
  current.scrollIntoView({block:"nearest"});
});
dismiss.addEventListener("click", () => {
  if (!dismiss.hidden) closeMenu();
});
compact.addEventListener("change", () => navigation(false));
sidebar.addEventListener("mousedown", event => {
  if (compact.matches && !event.target.closest("a")) event.preventDefault();
});
sidebar.addEventListener("click", event => {
  if (event.target.closest("a")) navigation(false);
});
document.addEventListener("focusin", event => {
  if (sidebar.classList.contains("expanded") && !sidebar.contains(event.target) &&
      event.target !== dismiss && !menu.contains(event.target)) navigation(false);
});

function filter() {
  const text = query.value.trim().toLowerCase();
  const primary = [], secondary = [];
  results.forEach((link, index) => {
    const label = labels[index];
    const hit = label.full.includes(text);
    if (link.hidden === hit) link.hidden = !hit;
    if (hit) (label.title.includes(text) ? primary : secondary).push(link);
  });
  matches = primary.concat(secondary);
  // Keep visual, Tab and arrow order identical without replacing agent-bound nodes.
  const nav = finder.querySelector("nav");
  if (finder.open) nav.scrollTop = 0;
  let cursor = nav.firstElementChild;
  for (const link of matches) {
    while (cursor?.hidden) cursor = cursor.nextElementSibling;
    if (cursor !== link) nav.insertBefore(link, cursor);
    else cursor = cursor.nextElementSibling;
  }
  status.textContent = matches.length ? matches.length + (matches.length === 1 ? " component" : " components")
                                      : "No matching components";
}
function resetSearch() {
  query.value = "";
  query.dispatchEvent(new Event("input", {bubbles:true}));
}
function openSearch() {
  if (sidebar.classList.contains("expanded") && sidebar.contains(document.activeElement)) menu.focus();
  navigation(false);
  resetSearch();
  finder.showModal();
  finder.querySelector("nav").scrollTop = 0;
  query.focus();
}
byId("search").addEventListener("click", openSearch);
byId("close").addEventListener("click", () => finder.close());
finder.addEventListener("click", event => {
  if (event.target !== finder) return;
  const box = finder.getBoundingClientRect();
  if (event.clientX < box.left || event.clientX > box.right ||
      event.clientY < box.top || event.clientY > box.bottom) finder.close();
});
finder.addEventListener("close", () => { if (!finder.open) resetSearch(); });
query.addEventListener("input", filter);
finder.addEventListener("keydown", event => {
  if (event.isComposing || event.defaultPrevented || event.ctrlKey || event.altKey ||
      event.metaKey || event.shiftKey) return;
  // Search fields otherwise consume Escape to clear their value first.
  if (event.key === "Escape") {
    event.preventDefault();
    finder.close();
    return;
  }
  if (event.target === query && event.key === "Enter") {
    event.preventDefault();
    matches[0]?.click();
    return;
  }
  if (event.key !== "ArrowDown" && event.key !== "ArrowUp") return;
  const index = matches.indexOf(event.target);
  if (index < 0 && event.target !== query) return;
  event.preventDefault();
  const next = event.key === "ArrowDown" ? index + 1 : index < 0 ? matches.length - 1 : index - 1;
  (matches[next] || query).focus();
});
document.addEventListener("keydown", event => {
  if (finder.open || event.defaultPrevented) return;
  if (event.key === "Escape" && sidebar.classList.contains("expanded")) {
    closeMenu();
  }
  if (event.key !== "/" || event.ctrlKey || event.altKey || event.metaKey ||
      event.target.closest("input,select,textarea,[contenteditable]")) return;
  event.preventDefault();
  openSearch();
});
if (preview) {
  const code = byId("source-code");
  const copy = byId("copy-code");
  const show = active => {
    preview.hidden = !active;
    code.hidden = active;
    byId("show-preview").setAttribute("aria-pressed", String(active));
    byId("show-code").setAttribute("aria-pressed", String(!active));
  };
  byId("show-preview").addEventListener("click", () => show(true));
  byId("show-code").addEventListener("click", () => show(false));
  let timer;
  copy.addEventListener("click", async () => {
    try {
      await navigator.clipboard.writeText(code.textContent);
      copy.lastChild.textContent = "Copied";
    } catch {
      show(false);
      const selection = getSelection();
      selection.selectAllChildren(code);
      copy.lastChild.textContent = "Copy selection";
    }
    clearTimeout(timer);
    timer = setTimeout(() => { copy.lastChild.textContent = "Copy JS"; }, 2000);
  });
}
// Bind only documentation controls. Examples own their agent bindings.
for (const area of document.querySelectorAll(".mast,#sidebar,#finder,.switcher,.cards,.actions,.files,.download,.verification,footer")) {
  area.dataset.gpuiScope = "docs-" + (area.id || area.className || area.localName);
  for (const el of area.querySelectorAll("a,button,input"))
    el.dataset.gpuiKey ||= el.id || "query";
  connectControls(area);
}
