import { inspectControl } from "./agent.js?v=77c2a9074bcdbf2d1fadafaa";
import { card, part, watchReset } from "./scale-base.js?v=4c346ee27f8da3f972790834";

// Plain native radios have four possible states. Additional ARIA state
// still goes through the general serializer on each event.
const extendedRadio = ":not([data-gpui-id][data-gpui-part][data-gpui-component][data-gpui-action][data-gpui-actions]),[role],[data-gpui-scope],[data-gpui-mirror],[aria-busy],[aria-invalid],[aria-checked],[aria-selected],[aria-pressed],[aria-expanded],[aria-current],[aria-valuenow]";
const radioStates = [false, true].flatMap(disabled =>
  [false, true].map(checked => JSON.stringify({disabled, checked})));

function trackChoices(host, group, sync, ids, interactive) {
  const choices = group.getElementsByTagName("input");
  let siblings;
  function mirrorChoices() {
    if (!siblings) {
      siblings = [...host.querySelectorAll(interactive)].filter(el =>
        el !== group && !(el.localName === "input" && group.contains(el)));
    }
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
  return {
    accepts:el => el.type === "radio" && group.parentElement === host && group.contains(el),
    publish:mirrorChoices,
    invalidate() { siblings = null; }
  };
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
    Object.assign(radio, {type:"radio", autocomplete:"off", name, value:i + 1, defaultChecked:value === i + 1});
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
  trackRadioGroup(stars, trackChoices);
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
