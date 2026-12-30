import { connectControls, inspectControl } from "./agent.js?v=d1d33a00f79d5803a8d877bb";

// Resolve ownership at reset time, including mounts inserted after creation.
// One listener per tree, with no strong references from the tree to sliders.
const resetHandlers = new WeakMap();
const resetScopes = new WeakMap();
function routeReset(event) {
  if (!event.isTrusted || !(event.target instanceof HTMLFormElement)) return;
  const fields = Object.getOwnPropertyDescriptor(HTMLFormElement.prototype, "elements").get.call(event.target);
  for (const field of fields) resetHandlers.get(field)?.(event);
}

function watchReset(input, handler, signal) {
  const tree = input.getRootNode();
  const scope = tree instanceof ShadowRoot ? tree : input.ownerDocument;
  const count = resetScopes.get(scope) || 0;
  if (!count) scope.addEventListener("reset", routeReset, true);
  resetScopes.set(scope, count + 1);
  resetHandlers.set(input, handler);
  signal.addEventListener("abort", () => {
    resetHandlers.delete(input);
    const remaining = resetScopes.get(scope) - 1;
    if (remaining) resetScopes.set(scope, remaining);
    else {
      scope.removeEventListener("reset", routeReset, true);
      resetScopes.delete(scope);
    }
  }, {once:true});
}

function part(parent, tag, name, classes = "", text = "") {
  const node = document.createElement(tag);
  node.dataset.gpuiPart = name;
  node.className = classes;
  node.textContent = text;
  parent.append(node);
  return node;
}

function card(host, kind, scope, label) {
  const root = part(host, "section", "root", "gk-stack gk-gap-4 gk-panel gk-rounded gk-p-5");
  root.dataset.gpuiScope = scope;
  root.dataset.gpuiComponent = kind;
  root.setAttribute("aria-label", label);
  const header = part(root, "div", "heading", "gk-row gk-between gk-gap-2");
  part(header, "strong", "title", "gk-title", label);
  const output = part(header, "output", "value", "gk-scale-value");
  const handlers = new AbortController();
  const binding = connectControls(root);
  return {
    root, output, options: {signal:handlers.signal},
    refreshThumb:binding.refreshSubtree, trackRadioGroup:binding.trackRadioGroup,
    publish(state) {
      root.dataset.gpuiState = JSON.stringify(state);
      binding.refresh();
    },
    mount: {root, destroy() {
      handlers.abort();
      binding.destroy();
      root.remove();
    }}
  };
}

/** Inclusive integer bounds. Give simultaneous instances distinct stable scopes. */
export function mountRangeSlider(host, {
  scope = "range-slider", label = "Price range", min = 0, max = 100,
  lower = min + Math.round((max - min) / 4), upper = max - Math.round((max - min) / 4),
  onChange
} = {}) {
  if (![min, lower, upper, max].every(Number.isSafeInteger) ||
      min >= max || lower < min || upper > max || lower > upper)
    throw new RangeError("Expected min ≤ lower ≤ upper ≤ max and min < max");
  const {root, output, options, publish, refreshThumb, mount} = card(host, "range-slider", scope, label);
  const rail = part(root, "div", "track", "gk-scale-track");
  const fill = part(rail, "div", "interval");
  function thumb(key, title, value) {
    const node = part(rail, "input", key);
    Object.assign(node, {type:"range", min, max, defaultValue:value, value});
    node.dataset.gpuiKey = key;
    node.dataset.gpuiAction = "set";
    node.setAttribute("aria-label", title);
    node.addEventListener("input", () => {
      cancel();
      settleReset();
      update(node, node.matches(":disabled") ? (node === low ? lower : upper) : node.valueAsNumber);
    }, options);
    return node;
  }
  const low = thumb("lower", "Minimum", lower);
  const high = thumb("upper", "Maximum", upper);
  const endpoints = part(root, "div", "bounds", "gk-row gk-between");
  part(endpoints, "span", "min", "", min);
  part(endpoints, "span", "max", "", max);

  function update(node, value) {
    const previous = node === low ? lower : upper;
    if (node === low) lower = Math.min(value, upper);
    if (node === high) upper = Math.max(value, lower);
    const next = node === low ? lower : upper;
    // Native input is mirrored during capture. Repair a clamped or pointer
    // value before returning, even when the accepted interval is unchanged.
    if (node && node.valueAsNumber !== next) {
      node.value = next;
      refreshThumb(node);
    }
    if (node && previous === next) return;
    if (node !== high) {
      high.setAttribute("aria-valuemin", lower);
      fill.style.insetInlineStart = (lower - min) * 100 / (max - min) + "%";
    }
    if (node !== low) {
      low.setAttribute("aria-valuemax", upper);
      fill.style.insetInlineEnd = (max - upper) * 100 / (max - min) + "%";
    }
    output.value = lower + " – " + upper;
    const state = {min, max, lower, upper};
    if (!node) publish(state);
    else {
      root.dataset.gpuiState = JSON.stringify(state);
      onChange?.(state);
    }
  }

  const initial = {lower, upper};
  let pendingReset;
  function settleReset() {
    const event = pendingReset;
    if (!event || event.eventPhase) return;
    pendingReset = null;
    if (event.defaultPrevented || options.signal.aborted) return;
    cancel();
    ({lower, upper} = initial);
    update();
  }
  watchReset(low, event => {
    if (event.target !== high.form) return;
    settleReset();
    pendingReset = event;
    // The browser restores default values after reset listeners finish.
    setTimeout(settleReset, 0);
  }, options.signal);
  let gesture;
  function cancel() {
    if (!gesture) return;
    const {id} = gesture;
    gesture = null;
    if (rail.hasPointerCapture(id)) rail.releasePointerCapture(id);
  }
  function drag(event) {
    settleReset();
    const current = gesture;
    if (!current || current.id !== event.pointerId || !rail.hasPointerCapture(current.id)) return;
    const end = event.type === "pointerup";
    const dx = event.clientX - current.x;
    const dy = Math.abs(event.clientY - current.y);
    let clientX = event.clientX;
    if (current.pending) {
      if (Math.max(Math.abs(dx), dy) < 8) {
        if (!end) return;
        clientX = current.x;
      } else if (dy >= Math.abs(dx)) return cancel();
      current.pending = false;
    }
    const box = rail.getBoundingClientRect();
    if (!box.width) return cancel();
    const rtl = getComputedStyle(rail).direction === "rtl";
    const x = rtl ? box.right - clientX : clientX - box.left;
    const ratio = Math.max(0, Math.min(1, x / box.width));
    const value = Math.round(min + ratio * (max - min));
    if (!current.thumb) {
      // Small offsets inside overlapping handles must not lock the wrong
      // thumb before a drag has a direction.
      const point = rtl ? box.right - current.x : current.x - box.left;
      const origin = min + point / box.width * (max - min);
      const overlap = lower === upper && Math.abs(origin - lower) * box.width <= 10 * (max - min);
      if (overlap && !end && (Math.abs(dx) < 2 || value === lower)) return;
      const towardLow = Math.abs(dx) < 2 ? value <= lower : (rtl ? dx > 0 : dx < 0);
      current.thumb = (overlap ? towardLow : origin <= (lower + upper) / 2) ? low : high;
      if (current.thumb.matches(":disabled")) return cancel();
      current.thumb.focus({preventScroll:true});
    }
    if (gesture !== current || options.signal.aborted) return;
    if (current.thumb.matches(":disabled")) return cancel();
    if (end) cancel();
    update(current.thumb, value);
  }
  rail.addEventListener("pointerdown", event => {
    settleReset();
    if (gesture || !event.isTrusted || !event.isPrimary || event.button !== 0 || event.defaultPrevented) return;
    event.preventDefault();
    rail.setPointerCapture(event.pointerId);
    gesture = {id:event.pointerId, x:event.clientX, y:event.clientY, pending:event.pointerType === "touch"};
    drag(event);
  }, options);
  for (const type of ["pointermove", "pointerup"]) rail.addEventListener(type, drag, options);
  for (const type of ["pointercancel", "lostpointercapture"]) rail.addEventListener(type, event => {
    if (gesture?.id === event.pointerId) cancel();
  }, options);
  options.signal.addEventListener("abort", cancel, {once:true});
  output.defaultValue = lower + " – " + upper;
  update();
  const lowId = low.dataset.gpuiId, highId = high.dataset.gpuiId;
  function inspect(id, config) {
    const node = id === lowId ? low : id === highId ? high : null;
    if (!node || options.signal.aborted || rail.parentNode !== root ||
        low.parentNode !== rail || high.parentNode !== rail ||
        low.dataset.gpuiId !== lowId || high.dataset.gpuiId !== highId ||
        !node.getClientRects().length) return null;
    const state = inspectControl(root, node, id, "set", config);
    if (!state) return null;
    settleReset();
    return {...state, min:node === low ? min : lower, max:node === low ? upper : max,
      value:node === low ? lower : upper};
  }
  function setValue(id, value) {
    if (!Number.isSafeInteger(value)) return false;
    const state = inspect(id);
    if (!state || state.disabled || value < state.min || value > state.max) return false;
    cancel();
    update(id === lowId ? low : high, value);
    return true;
  }
  return {...mount, inspect, setValue};
}

let groupId = 0;
export function mountRating(host, {scope = "rating", label = "Rating", value = 4, onChange} = {}) {
  if (!Number.isInteger(value) || value < 1 || value > 5)
    throw new RangeError("Expected a rating from 1 to 5");
  const {root, output, options, publish, mount, trackRadioGroup, refreshThumb:refresh} = card(host, "rating", scope, label);
  const stars = part(root, "div", "stars", "gk-stars");
  stars.setAttribute("role", "radiogroup");
  stars.setAttribute("aria-label", label);
  stars.dataset.gpuiAction = "select";
  const name = "gk-rating-" + ++groupId;
  const initial = value;
  const captions = ["Poor", "Fair", "Good", "Very good", "Excellent"];
  const caption = part(root, "span", "caption");
  const radios = captions.map((text, i) => {
    const star = part(stars, "label", "star");
    const radio = part(star, "input", "choice");
    Object.assign(radio, {type:"radio", name, value:i + 1, defaultChecked:value === i + 1});
    radio.dataset.gpuiKey = "star-" + (i + 1);
    radio.dataset.gpuiAction = "select";
    radio.setAttribute("aria-label", (i + 1) + " of 5, " + text);
    part(star, "span", "glyph", "", "★").setAttribute("aria-hidden", "true");
    radio.addEventListener("change", () => {
      settleReset();
      if (!intact()) return;
      if (!radio.checked || radio.matches(":disabled")) {
        restore();
        return;
      }
      // connectControls already mirrored the group during event capture.
      choose(i + 1, true);
    }, options);
    return radio;
  });
  function paint() {
    output.value = value + " / 5";
    caption.textContent = captions[value - 1];
    radios.forEach((radio, i) => radio.parentElement.classList.toggle("gk-filled", i < value));
  }
  output.defaultValue = initial + " / 5";
  paint();
  publish({value});
  trackRadioGroup(stars);
  const ids = radios.map(radio => radio.dataset.gpuiId);
  function intact() {
    const owner = radios[0].form;
    return !options.signal.aborted && stars.parentNode === root &&
      radios.every((radio, i) => radio.parentElement?.parentElement === stars &&
        radio.dataset.gpuiId === ids[i] && radio.name === name && radio.form === owner &&
        radio.type === "radio" && radio.value === String(i + 1));
  }
  function restore() {
    radios[value - 1].checked = true;
    refresh(stars);
  }
  function choose(next, native) {
    if (next === value) return;
    value = next;
    if (!native) restore();
    paint();
    root.dataset.gpuiState = JSON.stringify({value});
    onChange?.({value});
  }
  let pending;
  function settleReset() {
    const event = pending;
    if (!event || event.eventPhase) return;
    pending = null;
    // A reset listener can move the card before the native default
    // action. Only settle if the browser actually reset its output.
    if (event.defaultPrevented || !intact() || output.value !== output.defaultValue) return;
    value = initial;
    paint();
    publish({value});
  }
  // Native radio activation precedes click dispatch. A canceled click
  // rolls the selection back after capture has already published it.
  stars.addEventListener("click", event => {
    if (!radios.includes(event.target)) return;
    if (!event.isTrusted && inspect(event.target.dataset.gpuiId)?.disabled !== false)
      event.preventDefault();
    setTimeout(() => {
      if (event.defaultPrevented && intact()) refresh(stars);
    }, 0);
  }, {...options, capture:true});
  watchReset(radios[0], event => {
    if (!radios.every(radio => radio.form === event.target)) return;
    settleReset();
    pending = event;
    setTimeout(settleReset, 0);
  }, options.signal);
  function inspect(id, config) {
    const i = ids.indexOf(id);
    if (i < 0 || !intact() || !radios[i].getClientRects().length) return null;
    const state = inspectControl(root, radios[i], id, "select", config);
    if (!state) return null;
    settleReset();
    return {...state, value:i + 1, checked:radios[i].checked};
  }
  function select(id) {
    const state = inspect(id);
    if (!state || state.disabled) return false;
    choose(state.value, false);
    return true;
  }
  return {...mount, inspect, select};
}

export function mountScales(host) {
  const range = mountRangeSlider(host);
  const rating = mountRating(host);
  return {destroy() { range.destroy(); rating.destroy(); }};
}
