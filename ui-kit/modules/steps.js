import {connectControls} from "./agent.js?v=d1d33a00f79d5803a8d877bb";

let sequence = 0;
const layouts = ["list", "grid", "board"];
const defaults = [
  {label:"Design", description:"Choose colors and type for your site."},
  {label:"Review", description:"Check the layout on mobile and desktop."},
  {label:"Publish", description:"Your preview is ready to share."}
];

function part(parent, tag, name, text = "", classes = "") {
  const el = document.createElement(tag);
  el.className = classes;
  el.dataset.gpuiPart = name;
  el.textContent = text;
  parent.append(el);
  return el;
}

// Keep the same elements and IDs across selection, reset and keyboard navigation.
function mount(host, slug, title, count, initial, onChange, build) {
  function validate(i) {
    if (!Number.isInteger(i) || i < 0 || i >= count) throw new RangeError("Invalid selection");
  }
  validate(initial);
  let index = initial;
  const root = part(host, "section", "root", "", "gk-stack gk-gap-4 gk-panel gk-rounded gk-p-5 gk-steps-card");
  const uid = slug + "-" + ++sequence;
  root.dataset.gpuiScope = root.dataset.gpuiComponent = slug;
  root.dataset.gpuiId = uid;
  const heading = part(root, "strong", "title", title, "gk-title");
  heading.id = uid + "-heading";
  root.setAttribute("aria-labelledby", heading.id);
  const events = new AbortController();
  const render = build(root, uid, setIndex, events.signal);
  const binding = connectControls(root);
  function refresh() {
    root.dataset.gpuiState = JSON.stringify({index, count, ...render(index)});
    binding.refresh();
  }
  function setIndex(i) {
    validate(i);
    if (events.signal.aborted || index === i) return;
    index = i;
    refresh();
    onChange?.(i);
  }
  refresh();
  return {
    root, get index() { return index; }, setIndex, reset:() => setIndex(initial),
    destroy() { events.abort(); binding.destroy(); root.remove(); }
  };
}

function icon(parent, index) {
  const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
  svg.setAttribute("viewBox", "0 0 20 20");
  svg.setAttribute("aria-hidden", "true");
  const path = document.createElementNS(svg.namespaceURI, "path");
  path.setAttribute("d", [
    "M3 5h1m3 0h10M3 10h1m3 0h10M3 15h1m3 0h10",
    "M3 3h5v5H3zM12 3h5v5h-5zM3 12h5v5H3zM12 12h5v5h-5z",
    "M3 3h5v14H3zM12 3h5v9h-5z"
  ][index]);
  svg.append(path);
  parent.append(svg);
}

/** Layout switch with native radio behavior. onChange receives the zero-based index. */
export function mountSegmentedControl(host, {
  title = "Segmented control", labels = ["List", "Grid", "Board"], index = 0, onChange
} = {}) {
  if (labels.length !== layouts.length) throw new RangeError("Supply three layout labels");
  return mount(host, "segmented-control", title, labels.length, index, onChange, (root, uid, select, signal) => {
    const group = part(root, "div", "options", "", "gk-segments gk-soft");
    group.setAttribute("role", "radiogroup");
    group.setAttribute("aria-labelledby", uid + "-heading");
    group.dataset.gpuiId = uid + "-options";
    group.dataset.gpuiAction = "select";
    const inputs = labels.map((label, i) => {
      const option = part(group, "label", "option");
      const radio = part(option, "input", "segment");
      radio.type = "radio";
      radio.name = uid;
      radio.value = layouts[i];
      radio.dataset.gpuiId = uid + "-" + layouts[i];
      radio.dataset.gpuiAction = "select-" + layouts[i];
      const face = part(option, "span", "face");
      icon(face, i);
      part(face, "span", "label", label);
      radio.addEventListener("change", () => { if (radio.checked) select(i); }, {signal});
      radio.addEventListener("keydown", e => {
        if (e.key !== "Home" && e.key !== "End") return;
        e.preventDefault();
        const target = e.key === "Home" ? 0 : inputs.length - 1;
        inputs[target].focus();
        select(target);
      }, {signal});
      return radio;
    });
    return i => {
      inputs[i].checked = true;
      return {layout:layouts[i]};
    };
  });
}

export function mountStepper(host, {title = "Stepper", steps = defaults, index = 0, onChange} = {}) {
  return mount(host, "stepper", title, steps.length, index, onChange, (root, uid, select, signal) => {
    function action(parent, key, label, run) {
      const button = part(parent, "button", "action", label, "gk-control");
      button.type = "button";
      button.dataset.gpuiId = uid + "-" + key;
      button.dataset.gpuiAction = key;
      button.addEventListener("click", run, {signal});
      return button;
    }
    const list = part(root, "ol", "progress", "", "gk-step-track");
    const links = steps.map((step, i) => {
      const item = part(list, "li", "step");
      const button = action(item, "step-" + i, "", () => select(i));
      const mark = part(button, "span", "marker");
      mark.setAttribute("aria-hidden", "true");
      part(button, "span", "label", step.label);
      button.addEventListener("keydown", e => {
        const target = {ArrowLeft:i-1, ArrowRight:i+1, Home:0, End:steps.length-1}[e.key];
        if (!links[target]) return;
        e.preventDefault();
        links[target].button.focus();
        select(target);
      }, {signal});
      return {button, mark};
    });
    const summary = part(root, "div", "summary", "", "gk-stack gk-gap-2");
    summary.setAttribute("role", "status");
    const status = part(summary, "strong", "status");
    const description = part(summary, "span", "description");
    const controls = part(root, "div", "navigation", "", "gk-row gk-between gk-gap-2");
    let current;
    const back = action(controls, "back", "← Back", () => select(current-1));
    const next = action(controls, "next", "Next →", () => select(current+1));
    return i => {
      current = i;
      links.forEach(({button, mark}, j) => {
        button.setAttribute("aria-current", j === i ? "step" : "false");
        button.setAttribute("aria-label", `${j+1}. ${steps[j].label}${j < i ? ", completed" : ""}`);
        mark.textContent = j < i ? "✓" : String(j+1);
        mark.classList.toggle("gk-step-complete", j < i);
      });
      status.textContent = `Step ${i+1} of ${steps.length} · ${steps[i].label}`;
      description.textContent = steps[i].description;
      const active = document.activeElement;
      back.disabled = i === 0;
      next.disabled = i === steps.length - 1;
      if ((active === back && back.disabled) || (active === next && next.disabled)) links[i].button.focus();
      return {canBack:!back.disabled, canNext:!next.disabled};
    };
  });
}

export function mountSteps(host) {
  const segmented = mountSegmentedControl(host, {onChange:i => { preview.dataset.layout = layouts[i]; }});
  const preview = part(segmented.root, "ul", "preview", "", "gk-layout-preview");
  preview.dataset.layout = layouts[segmented.index];
  preview.setAttribute("aria-label", "Project folders");
  for (const name of ["Brand", "Web", "Print", "Icons"]) part(preview, "li", "folder", name);
  const stepper = mountStepper(host);
  return {
    segmented, stepper,
    reset() { segmented.reset(); stepper.reset(); },
    destroy() { segmented.destroy(); stepper.destroy(); }
  };
}
