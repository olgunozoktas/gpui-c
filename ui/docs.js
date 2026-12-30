import {connectControls} from "./modules/agent.js?v=63ccbfe975938afd28f7b1c0";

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
const theme = byId("theme");

function appearance(value) {
  document.documentElement.dataset.theme = value;
  theme.setAttribute("aria-pressed", String(value === "dark"));
  if (preview) preview.dataset.mode = value;
}
const themeKey = "gk-docs-theme";
function restoreTheme() {
  try {
    const saved = localStorage.getItem(themeKey);
    if (saved === "dark" || saved === "light") appearance(saved);
  } catch {}
}
appearance(document.documentElement.dataset.theme);
window.addEventListener("storage", event => {
  if (event.key === themeKey) restoreTheme();
});
window.addEventListener("pageshow", event => {
  if (event.persisted) restoreTheme();
});
// A different tab may have saved a preference while modules were loading.
restoreTheme();
theme.addEventListener("click", () => {
  const value = theme.getAttribute("aria-pressed") === "true" ? "light" : "dark";
  appearance(value);
  try { localStorage.setItem(themeKey, value); } catch {}
});
function navigation(open) {
  menu.setAttribute("aria-expanded", String(open));
  sidebar.classList.toggle("expanded", open);
}
menu.addEventListener("click", () => {
  navigation(!sidebar.classList.contains("expanded"));
  if (sidebar.classList.contains("expanded")) sidebar.querySelector("a").focus();
});
sidebar.addEventListener("click", () => navigation(false));
document.addEventListener("click", event => {
  if (!sidebar.contains(event.target) && !menu.contains(event.target)) navigation(false);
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
  query.focus();
}
byId("search").addEventListener("click", openSearch);
byId("close").addEventListener("click", () => finder.close());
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
    navigation(false);
    menu.focus();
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
