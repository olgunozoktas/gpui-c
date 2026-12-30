import { connectControls } from "./agent.js?v=85807da924480b2636bd35b7";
/** Render controls from the mounted GPUI-C catalog. The caller owns the runtime. */
function element(tag, classes, text) {
  const el = document.createElement(tag);
  el.className = classes;
  if (text !== undefined) el.textContent = text;
  return el;
}

export function mountPanel(host, runtime, sceneId, {dark = true} = {}) {
  const panel = element("section", "gk gk-stack gk-gap-4 gk-panel gk-rounded gk-p-5");
  const header = element("div", "gk-row gk-between gk-gap-2");
  const canvas = element("canvas", "");
  const props = element("div", "gk-grid gk-gap-4");
  const actions = element("div", "gk-row gk-gap-2");
  const details = element("details", "");
  const nodes = element("div", "");
  nodes.dataset.gpuiPart = "controls";
  details.append(element("summary", "", "Canvas controls"), nodes);
  panel.append(header, canvas, props, actions, details);
  host.append(panel);
  const width = () => Math.max(280, Math.min(760, canvas.clientWidth));
  let last = "", instance, observer;
  const controls = new Map();
  function sync() {
    const raw = canvas.dataset.gpuiState;
    if (!raw || raw === last || !instance) return;
    last = raw;
    const state = JSON.parse(raw);
    panel.dataset.mode = (state.dark ?? dark) ? "dark" : "light";
    for (const [key, {input, out}] of controls) {
      if (key === "value" && "min" in state && "max" in state) {
        input.min = state.min;
        input.max = state.max;
      }
      if (input.type === "checkbox") input.checked = state[key];
      else input.value = String(state[key]);
      if (out) out.value = String(state[key]);
    }
    connectControls(panel).refresh();
  }
  try {
    instance = runtime.mountCanvas(canvas, {sceneId, width:width(), height:320,
      measureHash:false, a11yRoot:nodes, onFrame:sync});
    const spec = instance.describe();
    if (!spec) throw new RangeError("Expected a catalog component scene");
    panel.dataset.gpuiScope = spec.id;
    canvas.setAttribute("aria-label", spec.name);
    canvas.tabIndex = 0;
    canvas.dataset.captureWheel = ["virtual-list","data-table"].includes(spec.id) ? "1" : "0";
    if (spec.id === "tabs") nodes.setAttribute("role", "tablist");
    header.append(element("strong", "gk-title", spec.name));
    function button(parent, id, label, fn) {
      const b = element("button", "gk-control", label);
      b.type = "button";
      b.dataset.gpuiPart = "action";
      b.dataset.gpuiAction = id;
      b.onclick = fn;
      parent.append(b);
    }
    function reset() {
      instance.triggerAction(1);
      for (const p of spec.props) {
        const v = p.key === "dark" ? Number(dark) : p.default;
        if (p.kind === "i32") instance.setPropI32(p.id, v);
        else instance.setPropF32(p.id, v);
      }
      last = "";
    }
    button(header, "reset", "Reset", reset);
    for (const p of spec.props) {
      const row = element("label", "gk-stack gk-gap-2");
      const line = element("span", "gk-row gk-between gk-gap-2", p.label);
      const input = element(p.type === "select" ? "select" : "input", "");
      const out = p.type === "range" ? element("output", "") : null;
      input.dataset.gpuiPart = "property";
      input.dataset.gpuiKey = p.key;
      input.setAttribute("aria-label", p.label);
      row.append(line);
      if (p.type === "select") {
        input.className = "gk-control";
        for (const opt of p.options) input.add(new Option(opt.t, String(opt.v)));
        row.append(input);
      } else if (out) {
        Object.assign(input, {type:"range", min:p.min, max:p.max, step:p.step});
        line.append(out);
        row.append(input);
      } else {
        input.type = "checkbox";
        line.append(input);
      }
      input.oninput = () => {
        const v = p.type === "bool" ? Number(input.checked) : Number(input.value);
        if (p.kind === "i32") instance.setPropI32(p.id, v);
        else instance.setPropF32(p.id, v);
        last = "";
      };
      controls.set(p.key, {input, out});
      props.append(row);
    }
    for (const a of spec.actions) button(actions, a.id, a.label, () => instance.triggerAction(a.id));

    if (!spec.actions.length) actions.remove();
    reset();
    const binding = connectControls(panel);
    observer = new ResizeObserver(() => instance.resize(width(), 320));
    observer.observe(panel);
    return {instance, setTheme(isDark) {
      dark = Boolean(isDark);
      instance.setPropI32(1, Number(dark));
      panel.dataset.mode = dark ? "dark" : "light";
    }, destroy() { observer.disconnect(); binding.destroy(); instance.destroy(); panel.remove(); }};
  } catch (error) {
    observer?.disconnect();
    instance?.destroy();
    panel.remove();
    throw error;
  }
}
