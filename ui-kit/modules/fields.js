import { connectControls } from "./agent.js?v=85807da924480b2636bd35b7";
/** Optional DOM examples. Mount inside a themed .gk container. */
let nextGroup = 0;

function element(tag, part, text = "", classes = "") {
  const node = document.createElement(tag);
  node.dataset.gpuiPart = part;
  node.textContent = text;
  node.className = classes;
  return node;
}

function control(tag, properties) {
  return Object.assign(element(tag, "control", "", "gk-control"), properties);
}

function choices(node, options) {
  for (const option of options) node.append(element("option", "option", option));
  return node;
}

// Editable values (including shortcut keys and OTP digits) stay in the input.
function presence(node) {
  return {filled: node.value !== "", valid: node.validity.valid};
}

export function mountFields(host) {
  const prefix = "gk-fields-" + ++nextGroup;
  const cards = [];
  const resets = [];

  function field(slug, title, node, read = presence, restore) {
    const card = element("section", "field", "", "gk-stack gk-gap-2 gk-panel gk-rounded gk-p-3");
    card.dataset.gpuiScope = card.dataset.gpuiComponent = slug;
    const label = element(node.matches("[role=radiogroup]") ? "span" : "label", "label", title);
    node.id = prefix + "-" + slug;
    node.dataset.gpuiComponent = slug;
    if (label instanceof HTMLLabelElement) label.htmlFor = node.id;
    const heading = element("div", "heading", "", "gk-row gk-between gk-gap-2");
    const reset = control("button", {type:"button", textContent:"Reset"});
    reset.dataset.gpuiPart = "action";
    reset.dataset.gpuiAction = "reset";
    reset.setAttribute("aria-label", "Reset " + title);
    heading.append(label, reset);
    card.append(heading, node);
    const initial = node.value;
    const selected = node.selectedIndex;
    function sync() {
      card.dataset.gpuiState = JSON.stringify(read(node));
    }
    function clear() {
      if (restore) restore();
      else if (selected !== undefined) node.selectedIndex = selected;
      else node.value = initial;
      sync();
      connectControls(host).refresh();
    }
    node.addEventListener("input", sync);
    node.addEventListener("change", sync);
    reset.addEventListener("click", clear);
    resets.push(clear);
    cards.push(card);
    sync();
    return card;
  }

  field("color-picker", "Accent color", control("input", {type:"color", value:"#5545cf"}),
    node => ({changed:node.value !== "#5545cf"}));
  field("number-input", "Quantity", control("input", {type:"number", min:1, max:99, value:3}),
    node => ({...presence(node), changed:node.value !== "3"}));
  field("date-picker", "Start date", control("input", {type:"date"}));
  field("time-field", "Start time", control("input", {type:"time"}));

  const group = element("div", "control", "", "gk-row gk-gap-2");
  group.setAttribute("role", "radiogroup");
  group.setAttribute("aria-label", "Density");
  const radios = ["Compact", "Roomy"].map((name, i) => {
    const label = element("label", "option", name, "gk-row gk-gap-2");
    const radio = element("input", "radio");
    Object.assign(radio, {type:"radio", name:prefix + "-density", value:name, checked:i === 0});
    label.prepend(radio);
    group.append(label);
    return radio;
  });
  field("radio", "Density", group,
    () => ({selected:radios.findIndex(node => node.checked)}), () => { radios[0].checked = true; });

  function select(slug, title, options, size = 1) {
    field(slug, title, choices(control("select", {size}), options),
      node => ({selected:node.selectedIndex}));
  }
  select("select", "Sort by", ["Name", "Modified", "Size"]);
  select("listbox", "Priority", ["Low", "Normal", "High"], 3);
  select("emoji-picker", "Reaction", ["👏 Applause", "🎉 Celebrate", "❤️ Love", "💡 Idea", "👍 Like"]);

  const combo = control("input", {type:"text", placeholder:"Choose or type a language"});
  const suggestions = choices(element("datalist", "suggestions"), ["C", "JavaScript", "Python", "Rust"]);
  suggestions.id = prefix + "-languages";
  combo.setAttribute("list", suggestions.id);
  field("datalist", "Language", combo).append(suggestions);

  const code = control("input", {type:"password", inputMode:"numeric", autocomplete:"off",
    maxLength:6, pattern:"[0-9]{6}", placeholder:"6 digits"});
  code.addEventListener("input", () => {
    code.value = code.value.replace(/[^0-9]/g, "");
  });
  field("otp-input", "One-time code", code, node => ({complete:node.value.length === 6}));

  const shortcut = control("input", {type:"text", readOnly:true, placeholder:"Press a key combination"});
  shortcut.addEventListener("keydown", event => {
    const key = event.key;
    if (event.isComposing || ["Tab", "Escape", "Control", "Shift", "Alt", "Meta", "AltGraph"].includes(key)) return;
    event.preventDefault();
    const keys = [event.ctrlKey && "Ctrl", event.altKey && "Alt", event.shiftKey && "Shift",
      event.metaKey && "Meta"].filter(Boolean);
    if (!keys.length && ["Backspace", "Delete"].includes(key)) shortcut.value = "";
    else shortcut.value = [...keys, key === " " ? "Space" : key.length === 1 ? key.toUpperCase() : key].join(" + ");
    shortcut.dispatchEvent(new Event("input", {bubbles:true}));
  });
  field("shortcut-input", "Keyboard shortcut", shortcut, node => ({assigned:!!node.value}));

  const toggle = control("button", {type:"button", textContent:"Bold"});
  function press(pressed) {
    toggle.setAttribute("aria-pressed", String(pressed));
    toggle.textContent = pressed ? "Bold · On" : "Bold · Off";
  }
  press(false);
  toggle.setAttribute("aria-label", "Bold");
  toggle.addEventListener("click", () => {
    press(toggle.getAttribute("aria-pressed") !== "true");
    toggle.dispatchEvent(new Event("input", {bubbles:true}));
  });
  field("toggle", "Text formatting", toggle, node => ({pressed:node.getAttribute("aria-pressed") === "true"}),
    () => press(false));

  field("file-name", "File name", control("input", {type:"text", placeholder:"notes.txt",
    spellcheck:false, maxLength:255, pattern:String.raw`[^\/\\]+`}));
  field("search", "Search", control("input", {type:"search", placeholder:"Search files"}));

  host.append(...cards);
  const binding = connectControls(host);
  return {
    reset() { for (const reset of resets) reset(); },
    destroy() { binding.destroy(); for (const card of cards) card.remove(); }
  };
}
