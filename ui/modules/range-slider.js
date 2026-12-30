import { inspectControl } from "./agent.js?v=77c2a9074bcdbf2d1fadafaa";
import { card, part, watchReset } from "./scale-base.js?v=4c346ee27f8da3f972790834";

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
    Object.assign(node, {type:"range", autocomplete:"off", min, max, defaultValue:value, value});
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
