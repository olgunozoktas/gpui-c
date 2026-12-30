import {connectControls, inspectControl, publishFieldError} from "./agent.js?v=2367bc1a735351dd53714a41";
import {bindCodeInput} from "./code-edit.js?v=30b9e463b346d1d1c1f30f38";

let nextId = 0;

export function mountOtpInput(host, {label = "Verification code", required = false} = {}) {
  if (typeof label !== "string" || !label.trim() || typeof required !== "boolean")
    throw new TypeError("Expected a nonempty label and boolean required option");
  const id = "gk-otp-" + ++nextId;
  const root = document.createElement("section");
  root.className = "gk-otp";
  Object.assign(root.dataset, {gpuiScope:id, gpuiComponent:"otp-input"});
  function part(tag, name, text = "") {
    const node = document.createElement(tag);
    node.dataset.gpuiPart = name;
    node.textContent = text;
    root.append(node);
    return node;
  }
  const title = part("label", "label", label);
  const clear = part("button", "reset", "Clear");
  clear.type = "button";
  clear.setAttribute("aria-label", "Clear " + label);
  const input = part("input", "input");
  Object.assign(input, {id, type:"password", inputMode:"numeric", maxLength:6, required,
    pattern:"[0-9]{6}", autocomplete:"off", dir:"ltr", placeholder:"– – – – – –"});
  title.htmlFor = id;
  const hint = part("span", "hint", "Type or paste six digits.");
  hint.id = id + "-hint";
  const error = part("span", "error");
  error.id = id + "-error";
  error.setAttribute("role", "status");
  input.setAttribute("aria-describedby", hint.id + " " + error.id);
  const inputId = id + "-input", resetId = id + "-reset";
  Object.assign(input.dataset, {gpuiId:inputId, gpuiAction:"set", gpuiComponent:"otp-input"});
  Object.assign(clear.dataset, {gpuiId:resetId, gpuiAction:"reset", gpuiComponent:"otp-input"});
  const lifetime = new AbortController();
  const options = {signal:lifetime.signal};
  host.append(root);
  const form = input.form;
  const binding = connectControls(root);
  const live = () => !lifetime.signal.aborted && root.parentNode === host &&
    input.parentNode === root && input.form === form;
  let code = "", revision = 0;
  const availability = new MutationObserver(() => {
    clear.disabled = input.disabled || input.readOnly || input.getAttribute("aria-disabled") === "true";
  });
  availability.observe(input, {attributes:true, attributeFilter:["disabled","readonly","aria-disabled"]});
  function inspect(key, config) {
    if (!live()) return null;
    const field = key === inputId;
    if (!field && (key !== resetId || clear.parentNode !== root || clear.form !== form)) return null;
    const result = inspectControl(root, field ? input : clear, key, field ? "set" : "reset", config);
    if (result && !field) {
      const state = inspect(inputId);
      if (!state) return null;
      result.disabled ||= state.disabled || state.readOnly;
    }
    if (result && field) {
      result.complete = /^[0-9]{6}$/.test(input.value);
      result.invalid = !!code;
      result.readOnly = input.readOnly;
    }
    return result;
  }
  function errors() {
    return code && inspect(inputId) ? [{id:inputId, code}] : [];
  }
  function sync(check) {
    ++revision;
    const complete = /^[0-9]{6}$/.test(input.value);
    const next = !check || complete ? "" : input.value ? "malformed" : input.required ? "required" : "";
    if (code !== next) {
      code = next;
      publishFieldError(input, code);
      if (code) input.setAttribute("aria-invalid", "true");
      else input.removeAttribute("aria-invalid");
      error.textContent = code === "required" ? "Enter your code." : code ? "Enter all six digits." : "";
    }
    const state = JSON.stringify({complete, invalid:!!code});
    if (root.dataset.gpuiState !== state) root.dataset.gpuiState = state;
    binding.refreshSubtree(input);
    return !code;
  }
  function validate() {
    const current = inspect(inputId);
    if (!current || current.disabled) return false;
    const valid = sync(true);
    if (!valid) input.focus();
    return valid;
  }
  function reset() {
    if (!live()) return;
    input.value = "";
    sync(false);
  }
  bindCodeInput(input, options, () => binding.refreshSubtree(input));
  input.addEventListener("input", () => sync(!!code), options);
  input.addEventListener("change", () => sync(true), options);
  input.addEventListener("blur", () => sync(true), options);
  input.addEventListener("invalid", () => sync(true), options);
  clear.addEventListener("click", () => {
    const field = inspect(inputId);
    if (!field || field.disabled || field.readOnly || inspect(resetId)?.disabled !== false) return;
    reset();
    input.focus();
    input.dispatchEvent(new Event("input", {bubbles:true}));
  }, options);
  form?.addEventListener("reset", event => {
    const token = revision;
    setTimeout(() => {
      if (revision === token && live() && !event.defaultPrevented) sync(false);
    }, 0);
  }, options);
  sync(false);
  return {root, inspect, errors, validate, reset, destroy() {
    if (lifetime.signal.aborted) return;
    lifetime.abort();
    availability.disconnect();
    publishFieldError(input, "");
    input.removeAttribute("aria-invalid");
    error.textContent = "";
    binding.destroy();
    input.value = "";
    root.remove();
  }};
}
