/** Local metadata only. Never serialize typed text, URLs, filenames or clipboard data. */
const interactive = "button,input,select,textarea,summary,a[href],[role=link],video[controls],[contenteditable]:not([contenteditable=false]),[role=radiogroup],[role=treeitem],[role=menuitem],[role=slider],[tabindex]";
const changeKeys = ["aria-busy","aria-invalid","aria-checked","aria-current","aria-selected","aria-pressed","aria-expanded","aria-disabled","disabled","open","aria-valuenow"];
const connected = new WeakMap();

export function connectControls(host) {
  if (connected.has(host)) return connected.get(host);
  const ids = new WeakMap();
  const counts = new Map();
  function sync(el) {
    if (!el?.matches?.(interactive) || el.matches("canvas,[data-gpui-mirror],[data-gpui-scope]")) return;
    const d = el.dataset;
    const scope = el.closest("[data-gpui-scope]")?.dataset.gpuiScope || "control";
    const type = el.getAttribute("role") || (el.localName === "input" ? el.type : el.localName);
    const action = d.gpuiAction || (el.matches("input,textarea,select,[contenteditable]:not([contenteditable=false])") ?
      (el.matches("input[type=checkbox],input[type=radio]") ? "toggle" : "set") :
      el.matches("summary") ? "toggle" : el.matches("a") ? "navigate" : el.matches("video") ? "playback" : "activate");
    const token = scope + "-" + (d.gpuiKey || action) + "-" + type;
    if (!ids.has(el)) {
      const index = (counts.get(token) || 0) + 1;
      counts.set(token, index);
      ids.set(el, d.gpuiId || token + "-" + index);
    }
    d.gpuiId ||= ids.get(el);
    d.gpuiPart ||= "control";
    d.gpuiComponent ||= type;
    d.gpuiAction ||= action;
    d.gpuiActions ||= JSON.stringify([action]);
    const state = {disabled:el.matches(":disabled,[aria-disabled=true]")};
    if (el.matches("input[type=radio],input[type=checkbox]")) state.checked = el.checked;
    if (el.matches("input[type=number],input[type=range]")) state.value = el.valueAsNumber;
    if (el.matches("input:not([type=radio],[type=checkbox],[type=range],[type=number]),textarea"))
      state.filled = !!el.value;
    if (el.matches("[role=radiogroup]")) state.index = [...el.querySelectorAll("input")].findIndex(n => n.checked);
    if (el.matches("select")) state.index = el.selectedIndex;
    if (el.matches("summary")) state.expanded = el.parentElement.open;
    if (el.matches("video")) state.paused = el.paused;
    for (const key of ["busy","invalid","checked","selected","pressed","expanded","current","valuenow"]) {
      const v = el.getAttribute("aria-" + key);
      if (v !== null) state[key] = v === "true" || (v !== "false" && v);
    }
    const json = JSON.stringify(state);
    if (d.gpuiState !== json) d.gpuiState = json;
  }
  function visit(node) {
    const components = "[data-gpui-scope][data-gpui-component]";
    const roots = node.matches(components) ? [node] : node.querySelectorAll(components);
    for (const root of roots) {
      root.dataset.gpuiId ||= root.dataset.gpuiScope;
      root.dataset.gpuiPart ||= "root";
    }
    sync(node);
    for (const el of node.querySelectorAll?.(interactive) || []) sync(el);
  }
  function event(e) {
    if (e.target.matches("details,input[type=radio]")) visit(e.target.parentElement.closest("[data-gpui-scope]") || host);
    else sync(e.target);
  }
  const observer = new MutationObserver(records => {
    for (const r of records) {
      if (r.type === "childList") { for (const n of r.addedNodes) if (n.nodeType === 1) visit(n); }
      else if (r.attributeName === "open") visit(r.target);
      else sync(r.target);
    }
  });
  const events = ["input","change","play","pause","toggle","click"];
  for (const key of events) host.addEventListener(key, event, true);
  observer.observe(host, {subtree:true, childList:true, attributes:true, attributeFilter:changeKeys});
  visit(host);
  const binding = {refresh:() => visit(host), refreshSubtree(node) {
    if (connected.get(host) === binding && node?.nodeType === 1 && host.contains(node)) visit(node);
  }, destroy() {
    observer.disconnect();
    for (const key of events) host.removeEventListener(key, event, true);
    connected.delete(host);
  }};
  connected.set(host, binding);
  return binding;
}
