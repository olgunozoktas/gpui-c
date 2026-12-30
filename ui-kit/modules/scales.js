import { connectControls } from "./agent.js?v=2367bc1a735351dd53714a41";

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
  const {root, output, options, publish, mount} = card(host, "range-slider", scope, label);
  const rail = part(root, "div", "track", "gk-scale-track");
  const fill = part(rail, "div", "interval");
  function thumb(key, title, value) {
    const node = part(rail, "input", key);
    Object.assign(node, {type:"range", min, max, value});
    node.dataset.gpuiKey = key;
    node.dataset.gpuiAction = "set";
    node.setAttribute("aria-label", title);
    node.addEventListener("input", () => update(node, node.valueAsNumber), options);
    return node;
  }
  const low = thumb("lower", "Minimum", lower);
  const high = thumb("upper", "Maximum", upper);
  const endpoints = part(root, "div", "bounds", "gk-row gk-between");
  part(endpoints, "span", "min", "", min);
  part(endpoints, "span", "max", "", max);

  function update(node, value) {
    const before = [lower, upper];
    if (node === low) lower = Math.min(value, upper);
    if (node === high) upper = Math.max(value, lower);
    low.value = lower;
    high.value = upper;
    low.setAttribute("aria-valuemax", upper);
    high.setAttribute("aria-valuemin", lower);
    fill.style.insetInlineStart = (lower - min) * 100 / (max - min) + "%";
    fill.style.insetInlineEnd = (max - upper) * 100 / (max - min) + "%";
    output.value = lower + " – " + upper;
    const state = {min, max, lower, upper};
    publish(state);
    if (before[0] !== lower || before[1] !== upper) onChange?.(state);
  }

  // The rail shares pointer input so coincident thumbs can separate in either
  // direction. Native range inputs handle keyboard and assistive technology.
  let active;
  function drag(event) {
    if (!rail.hasPointerCapture(event.pointerId)) return;
    const box = rail.getBoundingClientRect();
    const x = getComputedStyle(rail).direction === "rtl" ?
      box.right - event.clientX : event.clientX - box.left;
    const ratio = Math.max(0, Math.min(1, x / box.width));
    const value = Math.round(min + ratio * (max - min));
    if (!active) {
      if (lower === upper && value === lower) return;
      active = value <= (lower + upper) / 2 ? low : high;
      active.focus({preventScroll:true});
    }
    update(active, value);
  }
  rail.addEventListener("pointerdown", event => {
    if (!event.isPrimary || event.button !== 0) return;
    event.preventDefault();
    active = null;
    rail.setPointerCapture(event.pointerId);
    drag(event);
  }, options);
  rail.addEventListener("pointermove", drag, options);
  update();
  return mount;
}

let groupId = 0;
export function mountRating(host, {scope = "rating", label = "Rating", value = 4, onChange} = {}) {
  if (!Number.isInteger(value) || value < 1 || value > 5)
    throw new RangeError("Expected a rating from 1 to 5");
  const {root, output, options, publish, mount} = card(host, "rating", scope, label);
  const stars = part(root, "div", "stars", "gk-stars");
  stars.setAttribute("role", "radiogroup");
  stars.setAttribute("aria-label", label);
  stars.dataset.gpuiAction = "select";
  const name = "gk-rating-" + ++groupId;
  const captions = ["Poor", "Fair", "Good", "Very good", "Excellent"];
  const caption = part(root, "span", "caption");
  function render() {
    output.value = value + " / 5";
    caption.textContent = captions[value - 1];
    [...stars.children].forEach((star, i) => star.classList.toggle("gk-filled", i < value));
    publish({value});
  }
  captions.forEach((text, i) => {
    const star = part(stars, "label", "star");
    const radio = part(star, "input", "choice");
    Object.assign(radio, {type:"radio", name, value:i + 1, checked:value === i + 1});
    radio.dataset.gpuiKey = "star-" + (i + 1);
    radio.dataset.gpuiAction = "select";
    radio.setAttribute("aria-label", (i + 1) + " of 5, " + text);
    part(star, "span", "glyph", "", "★").setAttribute("aria-hidden", "true");
    radio.addEventListener("change", () => {
      value = i + 1;
      render();
      onChange?.({value});
    }, options);
  });
  render();
  return mount;
}

export function mountScales(host) {
  const range = mountRangeSlider(host);
  const rating = mountRating(host);
  return {destroy() { range.destroy(); rating.destroy(); }};
}
