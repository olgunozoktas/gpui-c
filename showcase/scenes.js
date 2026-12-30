import { connectControls } from "../ui-kit/modules/agent.js?v=2367bc1a735351dd53714a41";

const byId = id => document.getElementById(id);
const tabs = [...document.querySelectorAll("[data-scene-tab]")];
const panel = byId("scene-panel");
const canvas = byId("gpui-demo-canvas");
const commands = [...document.querySelectorAll("[data-scene-action]")];
const parityBtn = byId("btn-run-parity");
const parityOut = byId("parity-output");
let current = -1, instance, runtime;

const nav = byId("table-nav");
const seek = byId("table-seek");
const row = byId("table-row");
const visible = byId("table-visible");
const format = new Intl.NumberFormat("en-US");
connectControls(seek);
seek.onsubmit = event => {
  event.preventDefault();
  if (instance?.sceneId === 3 && row.validity.valid) instance.setPropF32(23, row.valueAsNumber * 24);
};
function reportRows() {
  if (instance?.sceneId !== 3 || canvas.dataset.gpuiScene !== "3") {
    visible.textContent = "";
    delete visible.dataset.gpuiState;
    return;
  }
  const state = JSON.parse(canvas.dataset.gpuiState);
  visible.dataset.gpuiState = canvas.dataset.gpuiState;
  visible.textContent = "Rows " + format.format(state.firstRow) + "–" + format.format(state.endRow - 1);
}
const rowObserver = new MutationObserver(reportRows);

function fitTable() {
  if (!instance) return;
  const width = Math.max(280, Math.min(800, canvas.parentElement.clientWidth));
  instance.resize(current === 3 ? width : 800, 500);
}
const tableSize = new ResizeObserver(fitTable);

function available() {
  tableSize.disconnect();
  if (current === 3) tableSize.observe(canvas.parentElement);
  fitTable();
  nav.hidden = current !== 3;
  for (const el of seek.elements) el.disabled = nav.hidden || !instance;
  rowObserver.disconnect();
  if (!nav.hidden && instance)
    rowObserver.observe(canvas, {attributes:true, attributeFilter:["data-gpui-state"]});
  reportRows();
  for (const button of commands) {
    button.hidden = Number(button.dataset.scene) !== current;
    button.disabled = button.hidden || !instance;
  }
  parityBtn.disabled = !instance;
  canvas.dataset.captureWheel = current === 3 ? "1" : "0";
}

function select(index, push = false) {
  if (index === current) return;
  current = index;
  const selected = tabs[index];
  if (push) {
    // Browsers can throttle history updates during sustained key repeat.
    try { history.pushState(null, "", "#scene=" + selected.dataset.slug); }
    catch { location.hash = "scene=" + selected.dataset.slug; }
  }
  for (const tab of tabs) {
    const active = tab === selected;
    tab.setAttribute("aria-selected", String(active));
    tab.tabIndex = active ? 0 : -1;
  }
  panel.setAttribute("aria-labelledby", selected.id);
  byId("scene-hint").textContent = selected.dataset.hint;
  canvas.setAttribute("aria-label", selected.textContent.trim() + " canvas");
  instance?.selectScene(index);
  available();
}

function fromURL() {
  const index = tabs.findIndex(tab => location.hash === "#scene=" + tab.dataset.slug);
  const focused = tabs.includes(document.activeElement);
  select(Math.max(0, index));
  if (focused) tabs[current].focus();
}
window.addEventListener("hashchange", fromURL);
for (const [index, tab] of tabs.entries()) {
  tab.onclick = () => select(index, true);
  tab.onkeydown = event => {
    if (event.altKey || event.ctrlKey || event.metaKey || event.shiftKey) return;
    let next;
    switch (event.key) {
      case "ArrowRight": next = (index + 1) % tabs.length; break;
      case "ArrowLeft": next = (index + tabs.length - 1) % tabs.length; break;
      case "Home": next = 0; break;
      case "End": next = tabs.length - 1; break;
      default: return;
    }
    event.preventDefault();
    select(next, true);
    tabs[next].focus();
  };
}
for (const button of commands) {
  button.onclick = () => {
    if (instance && instance.sceneId === Number(button.dataset.scene))
      instance.triggerAction(Number(button.dataset.sceneAction));
  };
}

canvas.addEventListener("gpui-mount", event => {
  instance = event.detail?.instance;
  runtime = event.detail?.runtime;
  panel.setAttribute("aria-busy", String(event.detail === null));
  if (instance && current !== instance.sceneId) instance.selectScene(current);
  available();
});
fromURL();
for (const host of [byId("scene-tabs"), byId("scene-actions"), byId("variant-toggle"), parityBtn]) connectControls(host);
const summary = panel.querySelector("summary");
const detailsBinding = connectControls(summary);
summary.parentElement.addEventListener("toggle", () => detailsBinding.refresh());

parityBtn.onclick = () => {
  if (!runtime) return;
  // The native trace resets its dashboard, scene, theme and pointer state.
  const ex = runtime.exports;
  const handle = ex.gpui_web_create(320, 180, 1);
  if (!handle) {
    parityOut.textContent = "No free WASM instance. Retry after closing another demo.";
    return;
  }
  try {
    const rc = ex.gpui_web_run_parity_trace(handle);
    const len = ex.gpui_web_parity_trace_len(handle);
    const lastW = len > 0 ? ex.gpui_web_parity_sidebar_w(handle, len - 1) : 0;
    const lastB0 = len > 0 ? ex.gpui_web_parity_bar0(handle, len - 1) : 0;
    const hash = (ex.gpui_web_parity_fb_hash_lo(handle) >>> 0).toString(16).padStart(8, "0");
    parityOut.textContent =
      `Parity 40-frame trace rc=${rc} | samples=${len} | final sidebar_w=${lastW.toFixed(4)} | final bar0=${lastB0.toFixed(4)} | fb_hash=0x${hash}`;
  } finally {
    ex.gpui_web_destroy(handle);
  }
};
