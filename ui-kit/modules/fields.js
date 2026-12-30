import { connectControls, controlAvailability, publishFieldError } from "./agent.js?v=2367bc1a735351dd53714a41";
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

// Stop once the selected range is full. Do not allocate a copy of a long
// clipboard string just to take its first few digits.
function codeDigits(text, room) {
  let result = "";
  for (let i = 0; result.length < room && i < text.length; ++i) {
    const n = text.charCodeAt(i);
    if (n >= 48 && n <= 57) result += text[i];
    else if (n >= 0xff10 && n <= 0xff19) result += n - 0xff10;
    else if (n >= 0x660 && n <= 0x669) result += n - 0x660;
    else if (n >= 0x6f0 && n <= 0x6f9) result += n - 0x6f0;
  }
  return result;
}

export function mountFields(host) {
  const prefix = "gk-fields-" + ++nextGroup;
  const cards = [];
  const resets = [];
  const lifetime = new AbortController();
  const options = {signal:lifetime.signal};
  const messages = {
    "number-input":"Enter a whole number from 1 to 99.",
    "file-name":"Remove slashes and backslashes.",
    "otp-input":"Enter all six digits.",
    "date-picker":"Enter a complete date.",
    "time-field":"Enter a complete time."
  };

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
    const message = messages[slug];
    let error, invalid = false;
    if (message) {
      error = element("span", "error", "", "gk-field-error");
      error.id = node.id + "-error";
      error.setAttribute("role", "status");
      node.setAttribute("aria-describedby", error.id);
      card.append(error);
    }
    function sync(event) {
      const state = JSON.stringify(read(node));
      if (card.dataset.gpuiState !== state) card.dataset.gpuiState = state;
      if (!error) return;
      // Avoid announcing an incomplete code on every digit.
      if (slug === "otp-input" && event?.type === "input" && !invalid) return;
      const next = !node.validity.valid;
      if (next === invalid) {
        if (event?.type === "blur") binding.refreshSubtree(node);
        return;
      }
      invalid = next;
      publishFieldError(node, invalid ? "malformed" : "");
      if (invalid) node.setAttribute("aria-invalid", "true");
      else node.removeAttribute("aria-invalid");
      error.textContent = invalid ? message : "";
      binding.refreshSubtree(node);
    }
    function clear() {
      if (restore) restore();
      else if (selected !== undefined) node.selectedIndex = selected;
      else node.value = initial;
      sync();
    }
    node.addEventListener("input", sync, options);
    node.addEventListener("change", sync, options);
    if (error) node.addEventListener("blur", sync, options);
    reset.addEventListener("click", () => {
      if (card.parentNode !== host || controlAvailability(reset)?.disabled !== false) return;
      clear();
      binding.refreshSubtree(card);
    }, options);
    resets.push({clear, sync, card, node});
    cards.push(card);
    sync();
    return card;
  }

  field("color-picker", "Accent color", control("input", {type:"color", defaultValue:"#5545cf"}),
    node => ({changed:node.value !== "#5545cf"}));
  field("number-input", "Quantity", control("input", {type:"number", min:1, max:99, defaultValue:"3"}),
    node => ({...presence(node), changed:node.value !== "3"}));
  field("date-picker", "Start date", control("input", {type:"date"}));
  field("time-field", "Start time", control("input", {type:"time"}));

  const group = element("div", "control", "", "gk-row gk-gap-2");
  group.setAttribute("role", "radiogroup");
  group.setAttribute("aria-label", "Density");
  const radios = ["Compact", "Roomy"].map((name, i) => {
    const label = element("label", "option", name, "gk-row gk-gap-2");
    const radio = element("input", "radio");
    Object.assign(radio, {type:"radio", name:prefix + "-density", value:name, defaultChecked:i === 0});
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
  function insertDigits(event, text) {
    if (event.defaultPrevented || !event.cancelable || code.readOnly ||
        controlAvailability(code)?.disabled !== false) return;
    const start = code.selectionStart, end = code.selectionEnd;
    const room = 6 - code.value.length + end - start;
    const digits = codeDigits(text, room);
    event.preventDefault();
    if (!digits) return;
    code.setRangeText(digits, start, end, "end");
    code.dispatchEvent(new Event("input", {bubbles:true}));
  }
  code.addEventListener("beforeinput", event => {
    if (event.isComposing || !event.inputType.startsWith("insert") ||
        !event.data || /^[0-9]{1,6}$/.test(event.data)) return;
    insertDigits(event, event.data);
  }, options);
  code.addEventListener("paste", event => {
    if (event.defaultPrevented || !event.clipboardData) return;
    const text = event.clipboardData.getData("text/plain");
    // Let native plain paste keep the browser's undo and change behavior.
    if (event.isTrusted && /^[0-9]{1,6}$/.test(text)) return;
    insertDigits(event, text);
  }, options);
  code.addEventListener("compositionend", () => {
    if (!/^[0-9]{0,6}$/.test(code.value)) code.dispatchEvent(new Event("input", {bubbles:true}));
  }, options);
  code.addEventListener("input", event => {
    if (event.isComposing) return;
    // Some input methods do not provide cancelable beforeinput events.
    const text = code.value;
    if (/^[0-9]{0,6}$/.test(text)) return;
    const caret = codeDigits(text.slice(0, code.selectionStart), 6).length;
    code.value = codeDigits(text, 6);
    code.setSelectionRange(caret, caret);
    binding.refreshSubtree(code);
  }, options);
  field("otp-input", "One-time code", code, node => ({complete:/^[0-9]{6}$/.test(node.value)}));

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
  }, options);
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
  }, options);
  field("toggle", "Text formatting", toggle, node => ({pressed:node.getAttribute("aria-pressed") === "true"}),
    () => press(false));

  field("file-name", "File name", control("input", {type:"text", placeholder:"notes.txt",
    spellcheck:false, maxLength:255, pattern:String.raw`[^\/\\]+`}));
  field("search", "Search", control("input", {type:"search", placeholder:"Search files"}));

  host.append(...cards);
  const binding = connectControls(host);
  const form = host.closest("form");
  form?.addEventListener("reset", event => {
    // The browser restores native defaults after dispatch. Read them only
    // once cancellation and the default action have both settled.
    setTimeout(() => {
      if (event.defaultPrevented || lifetime.signal.aborted || host.closest("form") !== form) return;
      for (const {card, node, sync} of resets) {
        if (card.parentNode !== host) continue;
        if (node === toggle) press(false);
        sync();
      }
      binding.refresh();
    }, 0);
  }, options);
  return {
    reset() {
      if (lifetime.signal.aborted) return;
      for (const {card, clear} of resets) if (card.parentNode === host) clear();
      binding.refresh();
    },
    destroy() {
      if (lifetime.signal.aborted) return;
      lifetime.abort();
      binding.destroy();
      for (const card of cards) card.remove();
    }
  };
}
