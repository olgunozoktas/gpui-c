import {connectControls, inspectControl, publishFieldError} from "./agent.js?v=77c2a9074bcdbf2d1fadafaa";
import {bindCodeInput} from "./code-edit.js?v=0ab026887fd1dde776d56941";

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
  let code = "", revision = 0, filled = false;
  const availability = new MutationObserver(() => {
    if (!live()) return;
    clear.disabled = input.disabled || input.readOnly || input.getAttribute("aria-disabled") === "true";
    if (code && !input.willValidate) sync(false);
    binding.refresh();
  });
  availability.observe(input, {attributes:true, attributeFilter:["disabled","readonly","aria-disabled"]});
  // A fieldset can disable both controls without mutating either one.
  for (let node = host.closest("fieldset"); node; node = node.parentElement?.closest("fieldset"))
    availability.observe(node, {attributes:true, attributeFilter:["disabled"]});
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
      result.invalid = !!code && input.willValidate;
      result.readOnly = input.readOnly;
    }
    return result;
  }
  function errors() {
    return code && inspect(inputId)?.invalid ? [{id:inputId, code}] : [];
  }
  function sync(check, captured = false) {
    if (!live()) return false;
    ++revision;
    const value = input.value;
    filled = !!value;
    const complete = /^[0-9]{6}$/.test(value);
    const wasInvalid = !!code;
    const next = !check || complete || !input.willValidate ? "" : filled ? "malformed" : input.required ? "required" : "";
    if (code !== next) {
      code = next;
      publishFieldError(input, code);
      if (code) input.setAttribute("aria-invalid", "true");
      else input.removeAttribute("aria-invalid");
      error.textContent = code === "required" ? "Enter your code." : code ? "Enter all six digits." : "";
    }
    const state = JSON.stringify({complete, invalid:!!code});
    if (root.dataset.gpuiState !== state) root.dataset.gpuiState = state;
    // Capture already published filled and disabled. Only a validity
    // transition requires a second publication during input or change.
    if (!captured || wasInvalid !== !!code) binding.refreshSubtree(input);
    return !code;
  }
  function validate() {
    const current = inspect(inputId);
    if (!current || current.disabled || current.readOnly) return false;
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
  input.addEventListener("input", () => sync(!!code, true), options);
  input.addEventListener("change", () => sync(true, true), options);
  input.addEventListener("blur", () => sync(true), options);
  input.addEventListener("invalid", () => sync(true), options);
  clear.addEventListener("click", () => {
    const field = inspect(inputId);
    if (!field || field.disabled || field.readOnly || inspect(resetId)?.disabled !== false) return;
    reset();
    input.focus();
    // Focusing may synchronously unmount or reassign this field.
    if (live()) input.dispatchEvent(new Event("input", {bubbles:true}));
  }, options);
  form?.addEventListener("reset", event => {
    const token = revision;
    setTimeout(() => {
      if (!live() || event.defaultPrevented) return;
      // A reset listener can validate the old draft before the browser
      // empties the input. Preserve later checks against the new value.
      if (revision === token || filled !== !!input.value) sync(false);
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
