import {connectControls, publishFieldError, controlAvailability, inspectControl} from "./agent.js?v=85807da924480b2636bd35b7";

const PAGE = 8;
let serial = 0;
const mounts = new WeakMap();

// Keep the temporary key set outside the mounted closures. Store the search
// column contiguously so filtering does not have to traverse row objects.
function snapshotOptions(options, value) {
  const keys = new Set();
  let initial = -1;
  // The iterator may yield a different number of entries from the declared length.
  // Bound speculative allocation for sparse arrays, without limiting accepted rows.
  const capacity = Math.min(options.length, 1 << 20);
  const ids = new Array(capacity), labels = new Array(capacity), details = new Array(capacity);
  const unavailable = new Array(capacity), texts = new Array(capacity);
  let index = 0;
  for (const item of options) {
    const {key, label, detail = "", disabled = false} = item ?? {};
    // A unique key increases the size by one. Avoid a second hash lookup.
    if (typeof key !== "string" || !key || keys.add(key).size !== index + 1 || typeof label !== "string" ||
        !label.trim() || typeof detail !== "string" || typeof disabled !== "boolean")
      throw new TypeError("Expected unique string keys and nonempty option labels");
    if (key === value && !disabled) initial = index;
    ids[index] = key;
    labels[index] = label;
    details[index] = detail;
    unavailable[index] = disabled;
    texts[index] = (label + " " + detail).toLowerCase();
    index++;
  }
  ids.length = labels.length = details.length = unavailable.length = texts.length = index;
  if (value !== null && initial < 0) throw new RangeError("Initial option unavailable");
  return {ids, labels, details, unavailable, texts, initial};
}

export function mountCombobox(host, {
  options, label = "Choose an option", hint = "Search by name or browse the list.",
  placeholder = "Search options", required = false, value = null, onChange
} = {}) {
  if (!Array.isArray(options) || (onChange != null && typeof onChange !== "function"))
    throw new TypeError("Expected an options array and an optional callback");
  if (mounts.has(host)) throw new Error("Destroy the previous combobox before mounting");
  const {ids, labels, details, unavailable, texts, initial} = snapshotOptions(options, value);

  const prefix = "gk-combo-" + ++serial;
  const controller = new AbortController();
  const {signal} = controller;
  const slots = new Map();
  const optionIds = new WeakMap();
  function part(parent, tag, name, text = "") {
    const el = host.ownerDocument.createElement(tag);
    el.dataset.gpuiPart = name;
    el.textContent = text;
    parent.append(el);
    return el;
  }
  const root = part(host, "section", "root");
  root.className = "gk-combobox";
  root.dataset.gpuiScope = root.dataset.gpuiComponent = "combobox";
  root.dataset.gpuiId = prefix;
  mounts.set(host, root);
  const owner = root.closest("form");
  function owned() {
    return mounts.get(host) === root && root.isConnected && root.parentNode === host &&
      root.closest("form") === owner && input.form === owner && input.parentNode === field;
  }
  function register(el, suffix, action, run) {
    const id = prefix + "-" + suffix;
    el.dataset.gpuiId = id;
    el.dataset.gpuiAction = action;
    const slot = {el, parent:el.parentNode, action, run};
    slots.set(id, slot);
    return el;
  }
  function button(parent, name, text, run) {
    const el = part(parent, "button", name, text);
    el.type = "button";
    return register(el, name, name, run);
  }
  const top = part(root, "div", "top");
  const title = part(top, "label", "label", label);
  title.htmlFor = prefix + "-input";
  if (required) part(title, "span", "required", " *").setAttribute("aria-hidden","true");
  button(top, "reset", "Reset", () => reset());
  const field = part(root, "div", "field");
  part(field, "span", "search").setAttribute("aria-hidden","true");
  const input = register(part(field, "input", "input"), "input", "set");
  input.id = title.htmlFor;
  input.autocomplete = "off";
  input.placeholder = placeholder;
  input.required = required;
  input.setAttribute("role","combobox");
  input.setAttribute("aria-autocomplete","list");
  input.setAttribute("aria-controls",prefix + "-list");
  const clear = button(field, "clear", "×", () => {
    commit(-1);
    if (owned()) input.focus({preventScroll:true});
  });
  clear.setAttribute("aria-label","Clear selection");
  const toggle = button(field, "toggle", "", () => {
    input.focus({preventScroll:true});
    if (enabled(input) && input.getRootNode().activeElement === input && !composing) open ? close() : show();
  });
  toggle.setAttribute("aria-label","Toggle options");
  toggle.setAttribute("aria-controls",prefix + "-list");
  const description = part(root, "div", "hint", hint);
  description.id = prefix + "-hint";
  const error = part(root, "div", "error", "Choose an option from the list.");
  error.id = prefix + "-error";
  error.setAttribute("role","alert");
  const popup = part(root, "div", "popup");
  const list = part(popup, "div", "list");
  list.id = prefix + "-list";
  list.setAttribute("role","listbox");
  list.setAttribute("aria-labelledby",title.id = prefix + "-label");
  const empty = part(popup, "div", "empty", "No matches. Try another search.");
  const footer = part(popup, "div", "footer");
  const status = part(footer, "span", "status");
  status.setAttribute("role","status");
  const prev = button(footer, "previous", "‹", () => page(-1));
  const next = button(footer, "next", "›", () => page(1));
  prev.setAttribute("aria-label","Previous options");
  next.setAttribute("aria-label","Next options");
  const binding = connectControls(root);
  let selected = initial, invalid = false, open = false, composing = false;
  let count = ids.length, active = -1, start = 0, query = "", revision = 0;
  let matches = new Uint32Array(ids.length);
  const indexAt = i => query ? matches[i] : i;
  const key = () => selected < 0 ? null : ids[selected];
  const visible = new Map();

  let pendingReset;
  // Programmatic reset can finish before the next task. A real reset
  // button can dispatch microtasks before the default action instead.
  function finishReset() {
    if (!pendingReset || pendingReset.event.eventPhase) return;
    const {event, before} = pendingReset;
    pendingReset = null;
    if (!event.defaultPrevented && before === revision) reset();
  }
  function slotFor(id) {
    const slot = slots.get(id);
    if (!slot || !owned()) return null;
    const {el,parent,action} = slot;
    if ((action === "select" && el.id !== id) || el.parentNode !== parent || !root.contains(el) || el.dataset.gpuiId !== id ||
        el.dataset.gpuiAction !== action || ("form" in el && el.form !== owner) ||
        (el.checkVisibility && !el.checkVisibility({visibilityProperty:true}))) return null;
    return slot;
  }
  function inspect(id, options) {
    finishReset();
    const slot = slotFor(id);
    if (!slot) return null;
    const snapshot = inspectControl(root, slot.el, id, slot.action, options);
    if (!snapshot || slots.get(id) !== slot || !owned()) return null;
    snapshot.disabled ||= input.readOnly || input.matches(":disabled,[aria-disabled=true]");
    if (slot.el === input) Object.assign(snapshot, {expanded:open, invalid, selected:selected >= 0});
    if (slot.action === "select") {
      snapshot.selected = slot.index === selected;
      snapshot.active = visible.get(active) === slot.el;
      snapshot.disabled ||= unavailable[slot.index];
    }
    return snapshot;
  }
  function enabled(el) {
    return !input.readOnly && slotFor(el.dataset.gpuiId)?.el === el &&
      controlAvailability(el)?.disabled === false && (el === input ||
        (slotFor(prefix+"-input") && controlAvailability(input)?.disabled === false));
  }
  function publish() {
    const expanded = String(open);
    input.setAttribute("aria-expanded",expanded);
    toggle.setAttribute("aria-expanded",expanded);
    publishFieldError(input, invalid ? "required" : "");
    input.setAttribute("aria-invalid",String(invalid));
    input.setAttribute("aria-describedby",invalid ? error.id : description.id);
    input.setCustomValidity(required && selected < 0 ? error.textContent : "");
    clear.hidden = !input.value;
    error.hidden = !invalid;
    description.hidden = invalid;
    popup.hidden = !open;
    root.dataset.gpuiState = JSON.stringify({expanded:open, selected:selected >= 0, invalid,
      count:open ? count : 0, offset:open ? start : 0});
    binding.refresh();
  }
  function retire() {
    input.removeAttribute("aria-activedescendant");
    for (const el of visible.values()) slots.delete(optionIds.get(el));
    visible.clear();
    list.replaceChildren();
  }
  function close() {
    open = false;
    active = -1;
    retire();
    publish();
  }
  function commit(index) {
    const changed = selected !== index;
    selected = index;
    composing = invalid = false;
    revision++;
    input.value = selected < 0 ? "" : labels[selected];
    close();
    if (changed) onChange?.(key());
  }
  function reset() {
    if (!owned()) return;
    revision++;
    composing = invalid = false;
    selected = initial;
    input.value = initial < 0 ? "" : labels[initial];
    close();
  }
  function seek(from, direction, limit = count) {
    for (let i=from; i>=0 && i<count && limit-- > 0; i+=direction)
      if (!unavailable[indexAt(i)]) return i;
    return -1;
  }
  function highlight(i) {
    visible.get(active)?.removeAttribute("data-active");
    active = i;
    const el = visible.get(i);
    if (!el) {
      input.removeAttribute("aria-activedescendant");
      return;
    }
    el.dataset.active = "";
    input.setAttribute("aria-activedescendant",el.id);
    if (i === start) { list.scrollTop = 0; return; }
    const y = el.offsetTop;
    if (y < list.scrollTop) list.scrollTop = y;
    else if (y+el.offsetHeight > list.scrollTop+list.clientHeight)
      list.scrollTop = y+el.offsetHeight-list.clientHeight;
  }
  function draw(offset, target) {
    retire();
    start = offset;
    const end = Math.min(count,start+PAGE);
    const fragment = root.ownerDocument.createDocumentFragment();
    for (let i=start; i<end; i++) {
      const index = indexAt(i);
      const el = part(fragment, "div", "option");
      el.id = prefix + "-option-" + index;
      el.tabIndex = -1;
      el.setAttribute("role","option");
      el.setAttribute("aria-selected",String(index === selected));
      el.setAttribute("aria-disabled",String(unavailable[index]));
      el.setAttribute("aria-posinset",String(i+1));
      el.setAttribute("aria-setsize",String(count));
      const name = part(el, "span", "name", labels[index]);
      if (details[index]) part(name, "small", "detail", details[index]);
      if (unavailable[index]) part(el, "small", "unavailable", "Unavailable");
      visible.set(i, el);
    }
    list.append(fragment);
    for (const [i,el] of visible) {
      const index = indexAt(i);
      register(el, "option-"+index, "select", () => {
        if (!unavailable[index] && !composing && enabled(input)) commit(index);
      });
      optionIds.set(el,el.id);
      slots.get(el.id).index = index;
    }
    status.textContent = count ? (start+1)+"–"+end+" of "+count : "0 results";
    empty.hidden = !!count;
    prev.disabled = !start;
    next.disabled = end === count;
    prev.hidden = next.hidden = count <= PAGE;
    list.scrollTop = 0;
    publish();
    highlight(target);
  }
  function show() {
    const text = selected < 0 ? input.value.trim().toLowerCase() : "";
    if (text !== query) {
      // A longer prefix can only narrow the previous matches. Compact in place.
      const narrow = query && text.startsWith(query);
      const size = narrow ? count : ids.length;
      let n = 0;
      if (text) for (let i=0; i<size; i++) {
        const index = narrow ? matches[i] : i;
        if (texts[index].includes(text)) matches[n++] = index;
      }
      count = text ? n : ids.length;
      query = text;
    }
    open = true;
    const i = selected >= 0 ? selected : seek(0,1);
    draw(i < 0 ? 0 : i-i%PAGE,i);
  }
  function page(direction) {
    const offset = start + direction*PAGE;
    if (!open || offset < 0 || offset >= count) return;
    input.focus({preventScroll:true});
    if (enabled(input) && input.getRootNode().activeElement === input && open) draw(offset,seek(offset,1,PAGE));
  }
  function edit() {
    if (!enabled(input)) return;
    const changed = selected >= 0;
    revision++;
    selected = -1;
    invalid = false;
    if (composing) close();
    else show();
    if (changed) onChange?.(null);
  }
  input.addEventListener("compositionstart", () => {
    if (enabled(input)) { composing = true; close(); }
  }, {signal});
  input.addEventListener("compositionend", () => {
    if (composing) { composing = false; edit(); }
  }, {signal});
  input.addEventListener("input",edit,{signal});
  input.addEventListener("click", () => {
    finishReset();
    if (enabled(input) && !open && !composing) show();
  }, {signal});
  input.addEventListener("keydown", e => {
    finishReset();
    if (composing || e.isComposing || e.defaultPrevented || e.ctrlKey || e.metaKey ||
        e.altKey || !enabled(input)) return;
    const k = e.key;
    if (k === "Tab") { if (open) close(); return; }
    if (e.shiftKey) return;
    if (!open && k !== "ArrowDown" && k !== "ArrowUp") return;
    if (!["ArrowDown","ArrowUp","Home","End","Enter","Escape","PageDown","PageUp"].includes(k)) return;
    e.preventDefault();
    if (!open) {
      show();
      if (k === "ArrowDown") return;
      if (selected < 0) highlight(-1);
    }
    if (k === "Escape") return close();
    if (k === "Enter") { visible.get(active)?.click(); return; }
    if (k === "PageDown" || k === "PageUp") return page(k === "PageDown" ? 1 : -1);
    const forward = k === "ArrowDown" || k === "Home";
    const from = k === "Home" ? 0 : k === "End" || (k === "ArrowUp" && active < 0) ? count-1 :
      active < 0 ? start : active+(forward ? 1 : -1);
    const i = seek(from,forward ? 1 : -1);
    if (i < 0) return;
    if (visible.has(i)) highlight(i);
    else draw(i-i%PAGE,i);
  }, {signal});
  root.addEventListener("mousedown", e => {
    if (e.target.closest('[role=option],button')) e.preventDefault();
  }, {signal});
  root.addEventListener("click", e => {
    finishReset();
    const el = e.target.closest('[role=option],button');
    if (!el || !enabled(el)) return;
    slots.get(el.dataset.gpuiId).run();
  }, {signal});
  root.addEventListener("focusout", e => {
    if (open && !root.contains(e.relatedTarget)) close();
  }, {signal});
  function rejectEmpty(e) {
    finishReset();
    if (!required || selected >= 0 || !enabled(input)) return;
    const first = !e.defaultPrevented;
    e.preventDefault();
    invalid = true;
    close();
    if (first) input.focus();
  }
  input.addEventListener("invalid",rejectEmpty,{signal});
  owner?.addEventListener("submit",rejectEmpty,{signal});
  owner?.addEventListener("reset", e => {
    pendingReset = {event:e, before:revision};
    setTimeout(finishReset,0);
  }, {signal});
  input.defaultValue = input.value = initial < 0 ? "" : labels[initial];
  publish();
  return {root, inspect, reset, get value() { finishReset(); return key(); },
    errors() {
      finishReset();
      const id = prefix+"-input";
      return invalid && inspect(id) ? [{id,code:"required"}] : [];
    },
    destroy() {
      if (signal.aborted) return;
      controller.abort();
      mounts.delete(host);
      binding.destroy();
      retire();
      pendingReset = onChange = matches = null;
      ids.length = labels.length = details.length = unavailable.length = texts.length = count = 0;
      selected = active = -1;
      open = invalid = composing = false;
      input.value = input.defaultValue = query = "";
      input.setCustomValidity("");
      publishFieldError(input, "");
      slots.clear();
      root.remove();
    }
  };
}
