import {connectControls, inspectControl} from "./agent.js?v=2367bc1a735351dd53714a41";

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
  title = "Your workspace", description = "Keep your projects and team in one place.", resizable = false
} = {}) {
  if (typeof resizable !== "boolean") throw new TypeError("Expected boolean resizable");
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
  if (!resizable) return {...connect(root), aside, main};

  const id = root.dataset.gpuiId + "-divider";
  const divider = part(root, "div", "divider", "gk-split-divider");
  root.insertBefore(divider, main);
  aside.id = root.dataset.gpuiId + "-aside";
  root.classList.add("gk-split-resizable");
  divider.tabIndex = 0;
  Object.assign(divider.dataset, {gpuiId:id, gpuiAction:"resize", gpuiComponent:"separator"});
  divider.setAttribute("role", "separator");
  divider.setAttribute("aria-orientation", "vertical");
  if (heading.textContent.trim()) divider.setAttribute("aria-labelledby", heading.id);
  else divider.setAttribute("aria-label", "Resize first panel");
  divider.setAttribute("aria-controls", aside.id);
  divider.setAttribute("aria-valuemin", "30");
  divider.setAttribute("aria-valuemax", "60");
  const events = new AbortController();
  const options = {signal:events.signal};
  const binding = connectControls(root);
  let ratio, drag;
  function publish(next) {
    if (next === ratio) return;
    ratio = next;
    root.style.setProperty("--gk-split-width", ratio + "%");
    root.dataset.gpuiState = JSON.stringify({hasDescription:!!description, ratio});
    divider.setAttribute("aria-valuenow", String(ratio));
    divider.setAttribute("aria-valuetext", ratio + "%");
    binding.refreshSubtree(divider);
  }
  publish(44);
  function inspect(key, config) {
    if (events.signal.aborted || key !== id || root.parentNode !== host ||
        divider.parentNode !== root || aside.parentNode !== root || main.parentNode !== root ||
        !divider.getClientRects().length) return null;
    const state = inspectControl(root, divider, id, "resize", config);
    if (state) state.ratio = ratio;
    return state;
  }
  function update(value) {
    if (!Number.isFinite(value) || inspect(id)?.disabled !== false) return false;
    publish(Math.max(30, Math.min(60, Math.round(value))));
    return true;
  }
  function setRatio(value) {
    if (!update(value)) return false;
    cancel();
    return true;
  }
  function reset() { return setRatio(44); }
  const direction = () => getComputedStyle(root).direction === "rtl" ? -1 : 1;
  divider.addEventListener("keydown", event => {
    if (event.defaultPrevented || event.isComposing || event.ctrlKey || event.metaKey || event.altKey) return;
    let next;
    if (event.key === "Home") next = 30;
    else if (event.key === "End") next = 60;
    else if (event.key === "ArrowLeft" || event.key === "ArrowRight")
      next = ratio + (event.key === "ArrowLeft" ? -1 : 1) * direction() * (event.shiftKey ? 5 : 1);
    else return;
    if (setRatio(next)) event.preventDefault();
  }, options);
  divider.addEventListener("dblclick", reset, options);
  divider.addEventListener("pointerdown", event => {
    if (drag || event.button !== 0 || !event.isPrimary || event.defaultPrevented ||
        inspect(id)?.disabled !== false) return;
    divider.focus({preventScroll:true});
    if (inspect(id)?.disabled !== false) return;
    const width = root.clientWidth;
    const rendered = root.getBoundingClientRect().width * width / root.offsetWidth;
    if (!rendered || !event.isTrusted) return;
    divider.setPointerCapture(event.pointerId);
    drag = {id:event.pointerId, start:event.clientX, top:event.clientY,
      pending:event.pointerType === "touch", ratio, width, scale:direction() * 100 / rendered};
  }, options);
  function cancel() {
    if (!drag) return;
    const pointer = drag.id;
    drag = null;
    if (divider.hasPointerCapture(pointer)) divider.releasePointerCapture(pointer);
  }
  function move(event) {
    if (drag?.id !== event.pointerId) return;
    const dx = event.clientX - drag.start;
    if (drag.pending) {
      // Wait for intent so a tap or native scroll cannot nudge the ratio.
      const dy = Math.abs(event.clientY - drag.top);
      if (Math.max(Math.abs(dx), dy) < 8) {
        if (event.type === "pointerup") cancel();
        return;
      }
      if (dy >= Math.abs(dx)) return cancel();
      drag.pending = false;
    }
    const next = drag.ratio + dx * drag.scale;
    if (!update(next) || event.type === "pointerup") cancel();
  }
  for (const type of ["pointermove", "pointerup"]) divider.addEventListener(type, move, options);
  for (const type of ["pointercancel", "lostpointercapture"]) divider.addEventListener(type, event => {
    if (drag?.id === event.pointerId) cancel();
  }, options);
  // Engines may blur a hidden separator before or after ResizeObserver.
  // Preserve the reading position without inserting another tab stop.
  root.tabIndex = -1;
  if (!heading.textContent.trim()) {
    root.removeAttribute("aria-labelledby");
    root.setAttribute("aria-label", "Split layout");
  }
  function focusStack() {
    if (events.signal.aborted || root.parentNode !== host || divider.parentNode !== root ||
        divider.getClientRects().length || !root.getClientRects().length) return;
    const active = root.getRootNode().activeElement;
    if (active === divider || root.ownerDocument.activeElement === root.ownerDocument.body)
      root.focus({preventScroll:true});
  }
  divider.addEventListener("blur", event => {
    if (!event.relatedTarget && !divider.getClientRects().length) queueMicrotask(focusStack);
  }, options);
  const resize = new ResizeObserver(() => {
    if (divider.matches(":focus")) focusStack();
    if (drag && (!divider.getClientRects().length || root.clientWidth !== drag.width)) cancel();
  });
  resize.observe(root);
  return {root, aside, main, inspect, setRatio, reset, destroy() {
    cancel();
    events.abort();
    resize.disconnect();
    binding.destroy();
    root.remove();
  }};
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
