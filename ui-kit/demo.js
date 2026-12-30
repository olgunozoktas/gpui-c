import { mountPanel } from "./modules/kit.js?v=883cee7448f8e1f6dd5c5729";

const select = document.querySelector("#kit-scene");
const host = document.querySelector("#kit-demo");
const result = document.querySelector("#kit-state");
const status = document.querySelector("#kit-status");
async function mountWasm() {
  try {
    const {loadGpuiWasmModule} = await import("../wasm/gpui-c.js?v=14d94bf2d54a585453bd3fad");
    const runtime = await loadGpuiWasmModule({trustedSha256:{"scalar": "bcb0a13cd5fecf915e505f611f43ccac7b64a3aa158f5601b9f959a9b37ccb91", "simd128": "3fe7c7a599d63bad124195cf65ee1052b03d61909a6cf8fe1ce1ae041b09ef6b"},baseDir:"../wasm",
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
    new MutationObserver(() => {
      panel.instance.setPropI32(1, Number(document.documentElement.dataset.theme === "dark"));
      host.firstElementChild.dataset.mode = document.documentElement.dataset.theme;
    }).observe(document.documentElement, {attributes:true, attributeFilter:["data-theme"]});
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

import { mountFields } from "./modules/fields.js?v=558c4b114c665272000181be";
import { mountNavigation } from "./modules/navigation.js?v=518063e5f0171c09b837e5f4";
const gallery = document.querySelector("#kit-gallery");
const theme = () => { gallery.dataset.mode = document.documentElement.dataset.theme; };
theme();
new MutationObserver(theme).observe(document.documentElement, {attributes:true, attributeFilter:["data-theme"]});
mountFields(gallery.querySelector("#fields"));
mountNavigation(gallery.querySelector("#navigation"));
import {mountWorkspace} from "./modules/workspace.js?v=f5c2fc2ea1c8072f5b3be57c";
mountWorkspace(gallery.querySelector("#workspace"));
import {mountOverlays} from "./modules/overlays.js?v=cfe3572b746a74f46ed63176";
mountOverlays(gallery.querySelector("#overlays"));
import {mountDocuments} from "./modules/documents.js?v=406ab39cad766a4822ac023b";
mountDocuments(gallery.querySelector("#documents"));
import {mountMedia} from "./modules/media.js?v=6355831e7204817753152086";
mountMedia(gallery.querySelector("#media"));

import { mountChoices } from "./modules/choices.js?v=183f27b5a4fd33c0968b0c5f";
mountChoices(gallery.querySelector("#choices"));
import { mountScales } from "./modules/scales.js?v=cd5e24a6593ab6a35933f59c";
mountScales(gallery.querySelector("#scales"));
import { mountSteps } from "./modules/steps.js?v=343970319739cd783167c177";
mountSteps(gallery.querySelector("#steps"));

import { mountDirectory } from "./modules/directory.js?v=5b9176c59077119cd387210c";
mountDirectory(gallery.querySelector("#directory"));

import {mountCombobox} from "./modules/combobox.js?v=dee3c5fb31d1cbd028b17b13";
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
import { mountDateRangePicker } from "./modules/period.js?v=a16dc96012584d220d6f0565";
mountDateRangePicker(gallery.querySelector("#period"), {
  month:"2024-02", value:{start:"2024-02-12", end:"2024-02-16"}
});
import {mountInvitations} from "./modules/invitations.js?v=03649bf21cd88df97d714d46";
import {mountSettings} from "./modules/settings.js?v=4fc3ed1a748953d2c22a512e";
import {mountAppShell} from "./modules/app-shell.js?v=9e642f0881c6534b2d94b812";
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
import {mountProjects} from "./modules/projects.js?v=24d467ef17f7d8b149348d34";
import {connectControls} from "./modules/agent.js?v=63ccbfe975938afd28f7b1c0";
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

import { mountInbox } from './modules/inbox.js?v=8317e06358c0dae20a6e40fc';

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
import {mountTasks} from "./modules/tasks.js?v=65a05dcd548ad53ba9d9855b";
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

import { mountButtons } from "./modules/shell.js?v=eb4c0c5512f12acadd83eda4";
import { mountAccount } from "./modules/account.js?v=43fcf8486f6980574a0f1f33";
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
