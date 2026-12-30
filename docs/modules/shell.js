import {connectControls} from "./agent.js?v=63ccbfe975938afd28f7b1c0";

let sequence = 0;
const variants = ["primary", "secondary", "quiet", "danger"];

function part(parent, tag, name, classes, text = "") {
  const el = document.createElement(tag);
  el.className = classes;
  el.dataset.gpuiPart = name;
  el.textContent = text;
  parent.append(el);
  return el;
}

function panel(host, scope, classes) {
  const root = part(host, "section", "root", "gk-panel gk-rounded " + classes);
  root.dataset.gpuiScope = root.dataset.gpuiComponent = scope;
  root.dataset.gpuiId = scope + "-" + ++sequence;
  return root;
}

function connect(root) {
  const binding = connectControls(root);
  return {root, destroy() { binding.destroy(); root.remove(); }};
}

/** Append application content to main. Destroy nested mounts before the layout. */
export function mountSplitLayout(host, {
  title = "Your workspace", description = "Keep your projects and team in one place."
} = {}) {
  const root = panel(host, "split-layout", "gk-split");
  root.dataset.gpuiState = JSON.stringify({hasDescription:!!description});
  const aside = part(root, "div", "aside", "gk-split-aside");
  part(aside, "strong", "brand", "gk-split-brand", "Orbit");
  const art = part(aside, "div", "art", "gk-split-art");
  art.setAttribute("aria-hidden", "true");
  const heading = part(aside, "h2", "title", "gk-split-title", title);
  heading.id = root.dataset.gpuiId + "-title";
  root.setAttribute("aria-labelledby", heading.id);
  if (description) part(aside, "p", "description", "gk-split-description", description);
  const main = part(root, "div", "main", "gk-split-main");
  return {...connect(root), aside, main};
}

/** Use inside a connectControls host. Set native disabled while busy. */
export function createButton({label, variant = "primary", type = "button", action = "activate"}) {
  if (!variants.includes(variant)) throw new RangeError("Unknown button variant");
  if (!["button", "submit", "reset"].includes(type)) throw new RangeError("Unknown button type");
  if (typeof label !== "string" || !label.trim()) throw new TypeError("Provide a button label");
  const button = document.createElement("button");
  button.type = type;
  button.textContent = label;
  button.className = "gk-button";
  button.dataset.variant = variant;
  button.dataset.gpuiId = "gk-button-" + ++sequence;
  button.dataset.gpuiPart = "button";
  button.dataset.gpuiAction = action;
  return button;
}

export function mountButtons(host) {
  const root = panel(host, "button-group", "gk-stack gk-p-5 gk-gap-4");
  const heading = part(root, "strong", "title", "gk-title", "Buttons");
  heading.id = root.dataset.gpuiId + "-title";
  root.setAttribute("aria-labelledby", heading.id);
  const row = part(root, "div", "variants", "gk-row gk-gap-2");
  const status = part(root, "span", "status", "", "Choose a button to try it.");
  status.setAttribute("role", "status");
  const events = new AbortController();
  let count = 0;
  root.dataset.gpuiState = JSON.stringify({action:null, count});
  for (const variant of variants) {
    const label = variant[0].toUpperCase() + variant.slice(1);
    const button = createButton({label, variant, action:variant});
    button.addEventListener("click", () => {
      root.dataset.gpuiState = JSON.stringify({action:variant, count:++count});
      status.textContent = `${label} activated · ${count} total`;
    }, {signal:events.signal});
    row.append(button);
  }
  const disabled = createButton({label:"Disabled", variant:"secondary", action:"disabled"});
  const busy = createButton({label:"Saving", action:"busy"});
  disabled.disabled = busy.disabled = true;
  busy.setAttribute("aria-busy", "true");
  row.append(disabled, busy);
  const binding = connect(root);
  return {root, destroy() { events.abort(); binding.destroy(); }};
}
