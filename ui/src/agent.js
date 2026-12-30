/** Local metadata only. Never serialize typed text, URLs, filenames or clipboard data. */
const interactive = "button,input,select,textarea,summary,a[href],[role=link],video[controls],[contenteditable]:not([contenteditable=false]),[role=radiogroup],[role=treeitem],[role=menuitem],[role=slider],[tabindex]";
const changeKeys = ["aria-busy","aria-invalid","aria-checked","aria-current","aria-selected","aria-pressed","aria-expanded","aria-disabled","disabled","open","aria-valuenow"];
// Plain native radios have four possible states. Additional ARIA state
// still goes through the general serializer on each event.
const extendedRadio = ":not([data-gpui-id][data-gpui-part][data-gpui-component][data-gpui-action][data-gpui-actions]),[role],[data-gpui-scope],[data-gpui-mirror],[aria-busy],[aria-invalid],[aria-checked],[aria-selected],[aria-pressed],[aria-expanded],[aria-current],[aria-valuenow]";
const radioStates = [false, true].flatMap(disabled =>
  [false, true].map(checked => JSON.stringify({disabled, checked})));
const connected = new WeakMap();
const publishers = new WeakMap();
const resetRoots = new WeakMap();

// The reset event targets the form, not its controls. A binding can be
// inside the form, or contain fields associated via the form attribute.
function onReset(event) {
  const form = event.target;
  if (!(form instanceof HTMLFormElement) || event.defaultPrevented) return;
  const work = [];
  // Named fields can shadow form.elements.
  const fields = Object.getOwnPropertyDescriptor(HTMLFormElement.prototype, "elements").get.call(form);
  for (const field of fields) {
    if (!field.matches("input,select,textarea")) continue;
    for (let host = field; host; host = host.parentElement) {
      const publish = publishers.get(host);
      if (publish) work.push({host, field, publish});
    }
  }
  if (!work.length) return;
  // A microtask can precede the native default action on a real click.
  setTimeout(() => {
    if (event.defaultPrevented || !form.isConnected) return;
    const done = new Set();
    for (const {host, field, publish} of work) {
      if (field.form !== form || !field.isConnected ||
          publishers.get(host) !== publish || !host.contains(field)) continue;
      if (!done.has(field)) {
        publish(field);
        done.add(field);
      }
      // A wider binding can own the group even if it shares the field.
      if (field.type !== "radio") continue;
      const group = field.closest('[role="radiogroup"]');
      if (group && !done.has(group) && host.contains(group)) {
        publish(group);
        done.add(group);
      }
    }
  }, 0);
}

// Publish only stable validation codes. Never use host or browser messages here.
export function publishFieldError(input, code) {
  if (!code) {
    if (input.hasAttribute("data-gpui-error")) input.removeAttribute("data-gpui-error");
    return;
  }
  if (code !== "required" && code !== "malformed" && code !== "duplicate" && code !== "too-long")
    throw new TypeError("Unknown field error code");
  if (input.getAttribute("data-gpui-error") !== code) input.setAttribute("data-gpui-error", code);
}

export function connectControls(host) {
  if (connected.has(host)) return connected.get(host);
  const ids = new WeakMap();
  const counts = new Map();
  function sync(el, selected) {
    if (!el?.matches?.(interactive) || el.matches("canvas,[data-gpui-mirror],[data-gpui-scope]")) return;
    const d = el.dataset;
    const type = el.getAttribute("role") || (el.localName === "input" ? el.type : el.localName);
    const action = d.gpuiAction || (el.matches("input,textarea,select,[contenteditable]:not([contenteditable=false])") ?
      (el.matches("input[type=checkbox],input[type=radio]") ? "toggle" : "set") :
      el.matches("summary") ? "toggle" : el.matches("a") ? "navigate" : el.matches("video") ? "playback" : "activate");
    if (!ids.has(el)) {
      const scope = el.closest("[data-gpui-scope]")?.dataset.gpuiScope || "control";
      const token = scope + "-" + (d.gpuiKey || action) + "-" + type;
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
    // Keep the input attribute selectors (including implicit text types)
    // off the button path. A role override can occur on any control.
    const tag = el.localName;
    if (tag === "input") {
      if (el.matches("input[type=radio],input[type=checkbox]")) state.checked = el.checked;
      else if (el.matches("input[type=number],input[type=range]")) state.value = el.valueAsNumber;
      else state.filled = !!el.value;
    } else if (tag === "textarea") state.filled = !!el.value;
    if (el.matches("[role=radiogroup]")) state.index = selected ?? [...el.querySelectorAll("input")].findIndex(n => n.checked);
    if (tag === "select") state.index = el.selectedIndex;
    if (tag === "summary") state.expanded = el.parentElement.open;
    if (tag === "video") state.paused = el.paused;
    for (const key of ["busy","invalid","checked","selected","pressed","expanded","current","valuenow"]) {
      const v = el.getAttribute("aria-" + key);
      if (v !== null) state[key] = v === "true" || (v !== "false" && v);
    }
    const json = JSON.stringify(state);
    if (d.gpuiState !== json) d.gpuiState = json;
  }
  function identifyRoot(root) {
    root.dataset.gpuiId ||= root.dataset.gpuiScope;
    root.dataset.gpuiPart ||= "root";
  }
  function visit(node) {
    const components = "[data-gpui-scope][data-gpui-component]";
    if (node.matches(components)) identifyRoot(node);
    for (const root of node.querySelectorAll(components)) identifyRoot(root);
    sync(node);
    for (const el of node.querySelectorAll?.(interactive) || []) sync(el);
  }
  let group, choices, siblings;
  function mirrorChoices() {
    let selected = -1;
    for (let i = 0; i < choices.length; i++) {
      const el = choices[i];
      if (el.checked && selected === -1) selected = i;
      if (el.type !== "radio" || !ids.has(el) || el.matches(extendedRadio)) {
        sync(el);
        continue;
      }
      const disabled = el.matches(":disabled,[aria-disabled=true]");
      const json = radioStates[(disabled ? 2 : 0) + Number(el.checked)];
      if (el.getAttribute("data-gpui-state") !== json) el.setAttribute("data-gpui-state", json);
    }
    sync(group, selected);
    for (const el of siblings) sync(el);
  }
  function event(e) {
    if (group && e.target.type === "radio" && group.contains(e.target)) {
      // A listener can extend the card between events before observers run.
      mutations(observer.takeRecords());
      if (!siblings) {
        // Rebuild only after structural changes. The review example adds
        // a reset button alongside the group after mounting.
        siblings = [...host.querySelectorAll(interactive)].filter(el =>
          el !== group && !(el.localName === "input" && group.contains(el)));
      }
      if (group.parentElement === host) {
        mirrorChoices();
        return;
      }
    }
    if (e.target.matches("details,input[type=radio]")) visit(e.target.parentElement.closest("[data-gpui-scope]") || host);
    else sync(e.target);
  }
  function mutations(records) {
    for (const r of records) {
      if (r.type === "childList") {
        // Text changes (output and caption) leave the radio structure intact.
        // Drop the cached sibling controls as soon as the tree changes.
        if (group && [...r.addedNodes, ...r.removedNodes].some(n => n.nodeType === 1))
          siblings = null;
        for (const n of r.addedNodes) if (n.nodeType === 1) visit(n);
      }
      else if (r.attributeName === "open" ||
               (r.attributeName === "disabled" && r.target.localName === "fieldset")) visit(r.target);
      else sync(r.target);
    }
  }
  const observer = new MutationObserver(mutations);
  // Share one listener per event root without retaining individual hosts.
  const root = host.getRootNode();
  const scope = root instanceof ShadowRoot ? root : host.ownerDocument;
  const count = resetRoots.get(scope) || 0;
  if (!count) scope.addEventListener("reset", onReset, true);
  resetRoots.set(scope, count + 1);
  publishers.set(host, sync);
  const events = ["input","change","play","pause","toggle","click"];
  for (const key of events) host.addEventListener(key, event, true);
  observer.observe(host, {subtree:true, childList:true, attributes:true, attributeFilter:changeKeys});
  visit(host);
  const binding = {trackRadioGroup(node) {
    // Opt in only for a component owning one self-contained radio group.
    // The live collection follows replacements without retaining old nodes.
    if (connected.get(host) !== binding || !host.contains(node) ||
        !node.matches('[role="radiogroup"]')) return false;
    group = node;
    choices = group.getElementsByTagName("input");
    siblings = null;
    return true;
  }, refresh() {
    if (connected.get(host) !== binding) return;
    // A complete scan supersedes queued changes. Mutations caused by the
    // scan itself must still be delivered, as must siblings of a partial scan.
    observer.takeRecords();
    siblings = null;
    visit(host);
  }, refreshSubtree(node) {
    if (connected.get(host) === binding && node?.nodeType === 1 && host.contains(node)) visit(node);
  }, destroy() {
    if (connected.get(host) !== binding) return;
    publishers.delete(host);
    const remaining = resetRoots.get(scope) - 1;
    if (!remaining) scope.removeEventListener("reset", onReset, true);
    resetRoots.set(scope, remaining);
    group = choices = siblings = null;
    observer.disconnect();
    for (const key of events) host.removeEventListener(key, event, true);
    connected.delete(host);
  }};
  connected.set(host, binding);
  return binding;
}

// Follow the focused modal through open shadow roots. closest() alone
// stops at the first shadow boundary, even when its host is inert.
// The live collection lets repeated lookups reuse the browser's dialog
// index when focus has fallen back to body (including a blurred modal).
export function controlAvailability(el) {
  const doc = el.ownerDocument;
  let active = doc.activeElement;
  let modal = null;
  while (active) {
    // A dialog containing the shadow host is invisible to closest() inside it.
    modal = active.closest("dialog:modal") || modal;
    if (!active.shadowRoot?.activeElement) break;
    active = active.shadowRoot.activeElement;
  }
  if (!active || active === doc.body) {
    const dialogs = doc.getElementsByTagName("dialog");
    for (let i = 0; i < dialogs.length; i++) {
      if (dialogs[i].matches(":modal")) {
        // DOM order cannot identify the top layer after focus is lost.
        if (modal) return null;
        modal = dialogs[i];
      }
    }
  }
  let inside = !modal;
  let disabled = el.matches(":disabled");
  for (let node = el; node; node = node.getRootNode().host) {
    if (node.closest("[hidden],[inert],[aria-hidden=true]")) return null;
    if (node.closest("[aria-disabled=true]")) disabled = true;
    if (modal && modal.contains(node)) inside = true;
  }
  return inside ? {disabled} : null;
}

// The caller owns identity resolution. Never read free text or generic dataset state.
export function inspectControl(root, el, controlId, action, {bounds = false, colors = false} = {}) {
  if (!el.isConnected || !root.contains(el) || el.dataset.gpuiId !== controlId || el.dataset.gpuiAction !== action) return null;
  const state = controlAvailability(el);
  if (!state) return null;
  const result = {id:controlId, action, disabled:state.disabled, focused:el.getRootNode().activeElement === el};
  const pressed = el.getAttribute("aria-pressed");
  if (pressed !== null) result.pressed = pressed === "true";
  if (el.localName === "select") result.index = el.selectedIndex;
  if (bounds === true) {
    const {x, y, width, height} = el.getBoundingClientRect();
    result.bounds = {x, y, width, height};
  }
  if (colors === true) {
    const {color, backgroundColor} = getComputedStyle(el);
    result.colors = {color, backgroundColor};
  }
  return result;
}

// Form slots are captured by the component, never resolved from caller selectors.
export function inspectFormControl(root, slot, id, phase, options) {
  if (!slot || slot.el.parentNode !== slot.parent) return null;
  const {el, action} = slot;
  // A form attribute can redirect an input or button without moving it.
  // Non-control targets such as the settings status span have no owner.
  if ("form" in el && el.form !== root) return null;
  const state = inspectControl(root, el, id, action, options);
  if (!state) return null;
  if (action === "reveal") state.pressed ??= false;
  else if ("pressed" in state) delete state.pressed;
  state.phase = phase;
  state.invalid = el.getAttribute("aria-invalid") === "true";
  if (action === "toggle") state.checked = el.checked;
  return state;
}
