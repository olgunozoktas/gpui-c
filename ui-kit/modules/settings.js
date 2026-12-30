import {connectControls, publishFieldError, inspectFormControl} from "./agent.js?v=d1d33a00f79d5803a8d877bb";
import {createButton} from "./shell.js?v=0b280de05b59fba5531b9707";

let sequence = 0;
const appearances = new Map([["system", "Use system"], ["light", "Light"], ["dark", "Dark"]]);

const nameMessages = {required:"Enter a workspace name.", "too-long":"Use 80 characters or fewer."};

function nameError(value) {
  if (!value.trim()) return "required";
  if (value.length > 80) return "too-long";
  return "";
}

function part(parent, tag, key, text = "") {
  const node = document.createElement(tag);
  node.dataset.gpuiPart = key;
  node.textContent = text;
  parent.append(node);
  return node;
}

/** Mount a local draft. Only the supplied save handler receives the name. */
export function mountSettings(host, {
  value = {name:"Forma Studio", appearance:"system", notifications:true},
  onSave = () => {}
} = {}) {
  const {name, appearance, notifications} = value;
  if (typeof name !== "string" || nameError(name) || /[\r\n]/.test(name)
      || !appearances.has(appearance) || typeof notifications !== "boolean" || typeof onSave !== "function")
    throw new TypeError("Invalid workspace settings or save callback");

  let saved = {name:name.trim(), appearance, notifications};
  const id = "settings-" + ++sequence;
  const lifetime = new AbortController();
  const {signal} = lifetime;
  const root = part(host, "form", "root");
  root.className = "gk-settings";
  root.dataset.gpuiScope = root.dataset.gpuiComponent = "settings";
  root.dataset.gpuiId = id;
  root.setAttribute("aria-label", "Workspace settings");
  root.noValidate = true;
  root.autocomplete = "off";
  const group = part(root, "div", "group");
  function field(key, label, help, tag = "input") {
    const row = part(group, "div", "row");
    const copy = part(row, "div", "copy");
    const caption = part(copy, "label", "label", label);
    const hint = part(copy, "span", "hint", help);
    const control = part(row, tag, key);
    caption.htmlFor = control.id = control.dataset.gpuiId = id + "-" + key;
    hint.id = control.id + "-hint";
    control.setAttribute("aria-describedby", hint.id);
    return control;
  }
  const title = field("name", "Workspace name", "Required · Up to 80 characters");
  title.type = "text";
  title.required = true;
  const error = part(title.parentNode, "span", "error");
  error.id = id + "-error";
  error.setAttribute("role", "alert");
  const hintId = title.getAttribute("aria-describedby");
  const mode = field("appearance", "Appearance", "Preferred color scheme", "select");
  for (const [key, label] of appearances) mode.add(new Option(label, key));
  const notify = field("notifications", "Weekly digest", "Get a summary of project activity");
  notify.type = "checkbox";
  const footer = part(root, "div", "footer");
  const status = part(footer, "span", "status");
  status.setAttribute("role", "status");
  status.tabIndex = -1;
  status.dataset.gpuiId = id + "-status";
  status.dataset.gpuiAction = "focus";
  const discard = createButton({label:"Discard", variant:"secondary", action:"discard"});
  const save = createButton({label:"Save changes", type:"submit", action:"save"});
  for (const button of [discard, save]) {
    button.dataset.gpuiPart = button.dataset.gpuiAction;
    button.dataset.gpuiId = id + "-" + button.dataset.gpuiPart;
    footer.append(button);
  }
  const fields = [title, mode, notify];
  let phase = "clean", nameCode = "";
  function restore(source) {
    title.value = source.name;
    mode.value = source.appearance;
    notify.checked = source.notifications;
  }
  function dirty() {
    return title.value !== saved.name || mode.value !== saved.appearance || notify.checked !== saved.notifications;
  }
  function render(next) {
    phase = next;
    const busy = next === "saving";
    const invalid = next === "invalid";
    const changed = dirty();
    root.dataset.gpuiState = JSON.stringify({phase, dirty:changed});
    root.setAttribute("aria-busy", String(busy));
    for (const field of fields) field.disabled = busy;
    save.disabled = discard.disabled = busy || !changed;
    save.setAttribute("aria-busy", String(busy));
    save.textContent = busy ? "Saving…" : next === "rejected" ? "Retry" : "Save changes";
    error.hidden = !invalid;
    nameCode = invalid ? nameError(title.value) : "";
    publishFieldError(title, nameCode);
    error.textContent = nameCode ? nameMessages[nameCode] : "";
    title.setAttribute("aria-invalid", String(invalid));
    title.setAttribute("aria-describedby", invalid ? hintId + " " + error.id : hintId);
    status.textContent = {
      clean:"", dirty:"Unsaved changes", invalid:"", saving:"Saving changes…",
      rejected:"Could not save. Try again.", saved:"Changes saved"
    }[next];
    status.dataset.phase = next;
  }
  restore(saved);
  render("clean");
  const binding = connectControls(root);
  const slots = new Map([...fields, status, discard, save].map(el =>
    [el.dataset.gpuiId, {el, parent:el.parentNode, action:el.dataset.gpuiAction}]));
  function inspect(controlId, options) {
    if (signal.aborted || root.parentNode !== host || root.dataset.gpuiId !== id) return null;
    const slot = slots.get(controlId);
    if (!slot || (slot.parent === footer ? footer.parentNode !== root
        : slot.parent.parentNode !== group || group.parentNode !== root)) return null;
    return inspectFormControl(root, slot, controlId, phase, options);
  }
  function edit(event) {
    if (phase === "saving" || !fields.includes(event.target)) return;
    const next = phase === "invalid" && nameError(title.value) ? "invalid" : dirty() ? "dirty" : "clean";
    const wasInvalid = phase === "invalid";
    if (next !== phase || wasInvalid) render(next);
    if (wasInvalid && next !== "invalid") binding.refreshSubtree(title);
  }
  for (const event of ["input", "change"]) root.addEventListener(event, edit, {signal});
  function reset(event) {
    event.preventDefault();
    if (phase === "saving" || !root.isConnected || !root.contains(discard) || discard.matches(":disabled")) return;
    restore(saved);
    render("clean");
    binding.refresh();
    title.focus();
  }
  root.addEventListener("reset", reset, {signal});
  discard.addEventListener("click", reset, {signal});
  root.addEventListener("submit", async event => {
    event.preventDefault();
    if (phase === "saving" || !root.isConnected
        || ![...fields, save].every(node => root.contains(node) && !node.matches(":disabled"))) return;
    // A host can restore the saved values without dispatching input.
    if (!dirty()) {
      if (phase === "invalid" || phase === "dirty" || phase === "rejected") {
        render("clean");
        binding.refresh();
      }
      return;
    }
    if (nameError(title.value)) {
      render("invalid");
      binding.refreshSubtree(title);
      title.focus();
      return;
    }
    if (!appearances.has(mode.value)) return;
    const original = {name:title.value, appearance:mode.value, notifications:notify.checked};
    const draft = {...original, name:original.name.trim()};
    const moveFocus = root.contains(root.getRootNode().activeElement);
    render("saving");
    binding.refresh();
    if (moveFocus) status.focus();
    if (signal.aborted) return;
    let accepted;
    try {
      accepted = await onSave({...draft}, {signal}) !== false;
    } catch {
      accepted = false;
    }
    if (signal.aborted) return;
    if (accepted) saved = draft;
    restore(accepted ? saved : original);
    render(accepted ? "saved" : "rejected");
    binding.refresh();
    if (!accepted && root.getRootNode().activeElement === status) save.focus();
  }, {signal});
  function errors() {
    const controlId = id + "-name";
    return nameCode && inspect(controlId)?.invalid ? [{id:controlId, code:nameCode}] : [];
  }
  return {root, inspect, errors, destroy() {
    lifetime.abort();
    binding.destroy();
    publishFieldError(title, "");
    root.remove();
  }};
}
