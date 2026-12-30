import { mountPanel } from "./modules/kit.js?v=0864f6c2e10ae8cd39052f02";

const select = document.querySelector("#kit-scene");
const host = document.querySelector("#kit-demo");
const result = document.querySelector("#kit-state");
const status = document.querySelector("#kit-status");
async function mountWasm() {
  try {
    const {loadGpuiWasmModule} = await import("../wasm/gpui-c.js?v=5b0295f42f76936a2e9251cb");
    const runtime = await loadGpuiWasmModule({trustedSha256:{"scalar": "ccd56dbb43ab4a5492ccb903d545fc4d976a9728f3b0ac9886197df9eed1308d", "simd128": "a1e04471b79d900bd0da3196e04d909d1ca8eec1d30df99a8090b9307d2ca644"},baseDir:"../wasm",
      forceScalar:new URLSearchParams(location.search).get("variant") === "scalar"});
    document.querySelector("#variant-toggle").textContent = runtime.meta.hasSimd128 ? "SIMD128" : "Scalar";
    let panel;
    const update = () => {
      const {id, sceneId, state} = panel.instance.describe();
      result.textContent = JSON.stringify({id, sceneId, state}, null, 2);
    };
    const observer = new MutationObserver(update);
    function render() {
      observer.disconnect();
      panel?.destroy();
      panel = mountPanel(host, runtime, Number(select.value), {dark:document.documentElement.dataset.theme === "dark"});
      observer.observe(host.querySelector("canvas"), {attributes:true, attributeFilter:["data-gpui-state"]});
      update();
    }
    render();
    select.onchange = render;
    select.disabled = false;
    status.textContent = "";
    window.addEventListener("gpui-theme", () => {
      panel.setTheme(document.documentElement.dataset.theme === "dark");
    });
  } catch {
    select.disabled = true;
    result.textContent = "No component state available.";
    const link = document.createElement("a");
    link.href = "#kit-gallery";
    link.textContent = "Browse HTML examples";
    status.replaceChildren("Renderer unavailable. Reload to retry or ", link, ".");
  }
}
void mountWasm();

import { mountFields } from "./modules/fields.js?v=4bfd16ba05fb2ae847eb0427";
import { mountNavigation } from "./modules/navigation.js?v=2d7361bd4fcfd3bd5b432e65";
const gallery = document.querySelector("#kit-gallery");
const theme = () => { gallery.dataset.mode = document.documentElement.dataset.theme; };
theme();
new MutationObserver(theme).observe(document.documentElement, {attributes:true, attributeFilter:["data-theme"]});
mountFields(gallery.querySelector("#fields"));
mountNavigation(gallery.querySelector("#navigation"));
import {mountWorkspace} from "./modules/workspace.js?v=002c588fcf5669509e1f9d56";
mountWorkspace(gallery.querySelector("#workspace"));
import {mountOverlays} from "./modules/overlays.js?v=236621bdf91073956cb75e11";
mountOverlays(gallery.querySelector("#overlays"));
import {mountDocuments} from "./modules/documents.js?v=3ec664e943eff8c80cb4fb48";
mountDocuments(gallery.querySelector("#documents"));
import {mountMedia} from "./modules/media.js?v=79af86cf8a460e71d75710f0";
mountMedia(gallery.querySelector("#media"));

import { mountChoices } from "./modules/choices.js?v=0a064b00415ea49105de654b";
mountChoices(gallery.querySelector("#choices"));
import { mountScales } from "./modules/scales.js?v=1f192887f3c5a9833d8811a7";
mountScales(gallery.querySelector("#scales"));
import { mountSteps } from "./modules/steps.js?v=08ad4400d24b9005f29c13fe";
mountSteps(gallery.querySelector("#steps"));

import { mountDirectory } from "./modules/directory.js?v=a4c0d707d8821845d5e1320f";
mountDirectory(gallery.querySelector("#directory"));

import {mountCombobox} from "./modules/combobox.js?v=fd395447735ff7513e52796d";
mountCombobox(gallery.querySelector("#location-picker"), {
  label:"Office location", placeholder:"Find an office", required:true,
  hint:"Search by city or country. Use the arrows and Enter to choose.",
  value:"cph", options:[
    {key:"ams",label:"Amsterdam",detail:"Netherlands"},
    {key:"ber",label:"Berlin",detail:"Germany"},
    {key:"cph",label:"Copenhagen",detail:"Denmark"},
    {key:"ist",label:"Istanbul",detail:"Türkiye"},
    {key:"lis",label:"Lisbon",detail:"Portugal"},
    {key:"lon",label:"London",detail:"United Kingdom",disabled:true},
    {key:"par",label:"Paris",detail:"France"},
    {key:"opo",label:"Porto",detail:"Portugal"},
    {key:"vie",label:"Vienna",detail:"Austria"}
  ]
});
import { mountDateRangePicker } from "./modules/period.js?v=222688a9e86e451716cb3517";
mountDateRangePicker(gallery.querySelector("#period"), {
  month:"2024-02", value:{start:"2024-02-12", end:"2024-02-16"}
});
import {mountInvitations} from "./modules/invitations.js?v=f53f8cbefa2d175e64d35aa8";
import {mountSettings} from "./modules/settings.js?v=6054fe73af3c61fefc93c441";
import {mountAppShell} from "./modules/app-shell.js?v=11bda27878adfb3452bf1616";
const studio = mountAppShell(gallery.querySelector("#app-shell"), {
  title:"Forma Studio",
  items:[
    {key:"overview", label:"Overview", icon:"grid"},
    {key:"projects", label:"Projects", icon:"layers"},
    {key:"tasks", label:"My tasks", icon:"list"},
    {key:"invitations", label:"Invitations", icon:"people"},
    {key:"settings", label:"Settings", icon:"page"}
  ],
  onChange:showStudio
});
const summary = document.createElement("div");
const preferences = document.createElement("div");
const invitations = document.createElement("div");
import {mountProjects} from "./modules/projects.js?v=6dfab2a9359348f42c90792b";
import {connectControls} from "./modules/agent.js?v=77c2a9074bcdbf2d1fadafaa";
const projects = document.createElement("div");
const portfolio = [
  {key:"p1", name:"Atlas · Web", status:"active", pinned:true, brief:"Review the checkout flow and confirm keyboard navigation."},
  {key:"p2", name:"Fieldnotes · iOS", status:"active", brief:"Design offline capture and the sync history."},
  {key:"p3", name:"Orbit · Desktop", status:"paused", brief:"Resume research after the next round of interviews."},
  {key:"p4", name:"Tide · Android", status:"active", brief:"Test the new forecast view on a compact display."},
  {key:"p5", name:"Bloom · Identity", status:"complete", brief:"Brand guidelines and color samples delivered."},
  {key:"p6", name:"Fern · Systems", status:"complete", brief:"Published the spring set of interface tokens."},
  {key:"p7", name:"Dawn · Print", status:"complete", brief:"Archived the studio print collection."},
  {key:"p8", name:"Halo · Motion", status:"paused", brief:"Collect feedback on reduced motion."},
  {key:"p9", name:"Slate · Icons", status:"complete", brief:"Delivered the toolbar icon set."}
];
studio.main.append(summary, preferences, invitations, projects);
const details = document.createElement("dialog");
details.setAttribute("aria-labelledby", "studio-project-title");
const title = document.createElement("strong");
title.id = "studio-project-title";
const brief = document.createElement("p");
const close = document.createElement("button");
close.type = "button";
close.textContent = "Close";
close.className = "gk-control";
close.dataset.gpuiId = "projects:close";
close.dataset.gpuiAction = "close";
close.addEventListener("click", () => details.close());
details.append(title, brief, close);
mountProjects(projects, {projects:portfolio, pageSize:6, onOpen(key) {
  const project = portfolio.find(p => p.key === key);
  title.textContent = project.name;
  brief.textContent = project.brief;
  details.showModal();
}});
projects.append(details);
connectControls(details);

import { mountInbox } from './modules/inbox.js?v=3a421200d37869f10b844cf4';

const inbox = mountInbox(gallery.querySelector('#inbox'), {
  id: 'inbox',
  pageSize: 3,
  items: [
    { key: 'review', kind: 'review', time: '5 min', title: 'Design approved',
      detail: 'Mia approved the new checkout flow.' },
    { key: 'comment', time: '24 min', title: 'New comment on Atlas',
      detail: 'Leo asked about the mobile layout.' },
    { key: 'release', kind: 'update', time: '1 hr', title: 'Release ready',
      detail: 'Version 2.4 is ready for testing.', read: true },
    { key: 'notes', time: 'Yesterday', title: 'Meeting notes',
      detail: 'Nora shared the project brief.' }
  ]
});
import {mountTasks} from "./modules/tasks.js?v=5096b8a28f58307f6b8623a0";
const tasks = document.createElement("div");
studio.main.append(tasks);
mountTasks(tasks, {pageSize:2, tasks:[
  {key:"t1", title:"Plan interviews", status:"todo"},
  {key:"t2", title:"Sketch the new onboarding flow", status:"todo"},
  {key:"t3", title:"Check focus order", status:"doing"},
  {key:"t4", title:"Review icons", status:"doing"},
  {key:"t5", title:"Publish color tokens", status:"done"},
  {key:"t6", title:"Update release notes", status:"done"}
]});
mountInvitations(invitations);
mountSettings(preferences, {
  async onSave(value, {signal}) {
    await new Promise(resolve => setTimeout(resolve, 300));
    if (!signal.aborted) previewAppearance(value.appearance);
  }
});
function previewAppearance(mode) {
  const dark = mode === "system" ? matchMedia("(prefers-color-scheme: dark)").matches : mode === "dark";
  studio.root.classList.add("gk");
  studio.root.dataset.mode = dark ? "dark" : "light";
}
function showStudio(key) {
  preferences.hidden = key !== "settings";
  invitations.hidden = key !== "invitations";
  tasks.hidden = key !== "tasks";
  projects.hidden = key !== "projects";
  if (projects.hidden && details.open) details.close();
  summary.hidden = !preferences.hidden || !invitations.hidden || !projects.hidden || !tasks.hidden;
  if (summary.hidden) return;
  const rows = {
    overview:[["Active projects", "03"], ["Tasks in review", "08"], ["Completed this week", "24"]],
  };
  const list = document.createElement("dl");
  list.className = "studio-list";
  for (const [name, value] of rows[key]) {
    const row = document.createElement("div");
    const label = document.createElement("dt");
    const detail = document.createElement("dd");
    label.textContent = name;
    detail.textContent = value;
    row.append(label, detail);
    list.append(row);
  }
  summary.replaceChildren(list);
}
showStudio("overview");

import { mountButtons } from "./modules/shell.js?v=a90df5965638d47647a929df";
import { mountAccount } from "./modules/account.js?v=c766aa27e62b0bee4eb040be";
mountButtons(gallery.querySelector("#buttons"));
const account = mountAccount(gallery.querySelector("#account"));
// Keep fragment IDs local to this gallery, including user-initiated mode changes.
function accountAnchor() {
  const form = account.root.querySelector("form");
  if (form) form.id = "example-" + form.dataset.gpuiScope;
}
accountAnchor();
new MutationObserver(accountAnchor).observe(account.root.querySelector("form").parentNode, {childList:true});
const accountLinks = ["#example-login", "#example-forgot-password"];
const toolbar = document.querySelector(".topbar");
function showField(field) {
  const box = field.getBoundingClientRect();
  if (box.top < Math.max(0, toolbar.getBoundingClientRect().bottom) + 5 || box.bottom > innerHeight - 5) {
    field.scrollIntoView({block:"center", behavior:"instant"});
  }
}
account.root.addEventListener("focusin", e => showField(e.target));
const studioLinks = ["#example-settings", "#example-invitations", "#example-projects", "#example-tasks"];
function routeExample() {
  if (studioLinks.includes(location.hash)) {
    studio.select(location.hash.slice(9));
    // The browser may align the nested fragment after this module runs.
    // Give that target the same final scroll position as the entire shell.
    const panel = document.getElementById(location.hash.slice(1));
    const offset = panel.getBoundingClientRect().top - studio.root.getBoundingClientRect().top;
    const margin = parseFloat(getComputedStyle(studio.root).scrollMarginTop) || 0;
    panel.style.scrollMarginTop = (offset + margin) + "px";
    studio.root.scrollIntoView({behavior:"instant"});
  } else if (location.hash === "#example-app-shell") {
    studio.select("overview");
    studio.root.scrollIntoView({behavior:"instant"});
  } else if (accountLinks.includes(location.hash)) {
    account.setMode(location.hash.slice(9));
    const email = account.root.querySelector("input[type=email]");
    email.focus({preventScroll:true});
    account.root.scrollIntoView({behavior:"instant"});
    showField(email);
  } else if (location.hash.startsWith("#example-")) {
    document.getElementById(location.hash.slice(1))?.scrollIntoView({behavior:"instant"});
  }
}
window.addEventListener("hashchange", routeExample);
gallery.ownerDocument.querySelector(".kit-jumps").addEventListener("click", e => {
  if (e.defaultPrevented || e.button !== 0 || e.ctrlKey || e.metaKey || e.altKey || e.shiftKey) return;
  const link = e.target.closest("a[href]");
  if (link?.hash !== location.hash) return;
  // Repeating a native fragment jump can blur the email after we focus it.
  if (accountLinks.includes(link.hash)) e.preventDefault();
  routeExample();
});

for (const example of gallery.querySelectorAll("[data-gpui-scope]")) {
  if (example.closest("#account") && example !== account.root) continue;
  const target = "example-" + example.dataset.gpuiScope;
  if (!example.id) example.id = target;
  else example.firstElementChild.id = target;
  example.dataset.gpuiId ||= example.dataset.gpuiScope;
}
document.querySelector("#kit-startup").hidden = true;
routeExample();

// Initial fragment navigation can blur the input after routeExample runs.
const initialAccount = location.hash;
if (accountLinks.includes(initialAccount)) {
  window.addEventListener("pageshow", event => {
    if (!event.persisted) requestAnimationFrame(() => {
      if (location.hash === initialAccount && document.activeElement === document.body) {
        account.root.querySelector("input[type=email]")?.focus({preventScroll:true});
      }
    });
  }, {once:true});
}
