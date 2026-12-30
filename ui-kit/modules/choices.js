import {connectControls} from "./agent.js?v=d1d33a00f79d5803a8d877bb";

let serial = 0;

function part(parent, tag, name, text = "", classes = "") {
  const el = document.createElement(tag);
  el.dataset.gpuiPart = name;
  el.className = classes;
  el.textContent = text;
  parent.append(el);
  return el;
}

function card(host, slug, label, read, onChange) {
  const root = part(host, "section", "root", "", "gk-choice gk-panel gk-rounded gk-stack gk-gap-4 gk-p-5");
  root.dataset.gpuiComponent = root.dataset.gpuiScope = slug;
  const prefix = slug + "-" + ++serial;
  root.dataset.gpuiId = prefix;
  root.setAttribute("aria-label", label);
  const header = part(root, "div", "header", "", "gk-row gk-between gk-gap-2");
  part(header, "strong", "title", label, "gk-title");
  const status = part(header, "output", "count");
  const binding = connectControls(root);
  const controller = new AbortController();
  const {signal} = controller;
  let next = 0;
  function button(parent, action, text, run) {
    const el = part(parent, "button", action, text, "gk-control");
    el.type = "button";
    el.dataset.gpuiId = prefix + "-" + action + "-" + ++next;
    el.dataset.gpuiAction = action;
    el.addEventListener("click", run, {signal});
    return el;
  }
  function publish(state, count, changed = false) {
    root.dataset.gpuiState = JSON.stringify(state);
    status.value = count;
    binding.refresh();
    if (changed) onChange?.(read());
  }
  const instance = {root, get value() { return read(); }, destroy() {
    controller.abort();
    binding.destroy();
    root.remove();
  }};
  return {root, button, publish, signal, prefix, instance};
}

/** Tag strings live in the input, visible chips and callback, never in IDs or state. */
export function mountTagInput(host, {label = "Tags", value = [], onChange} = {}) {
  const tags = [];
  const {root, button, publish, signal, prefix, instance} =
    card(host, "tag-input", label, () => tags.map(t => t.text), onChange);
  const chips = part(root, "div", "tags", "", "gk-row gk-gap-2");
  const bar = part(root, "div", "entry", "", "gk-row gk-gap-2");
  const input = part(bar, "input", "input", "", "gk-control");
  input.dataset.gpuiId = prefix + "-input";
  input.setAttribute("aria-label", label);
  input.autocomplete = "off";
  input.placeholder = "Type a tag";
  const submit = button(bar, "submit", "Add", commit);
  const help = part(root, "small", "hint");
  help.id = prefix + "-hint";
  help.setAttribute("aria-live", "polite");
  input.setAttribute("aria-describedby", help.id);
  let editing = null;

  function refresh(changed = false) {
    submit.textContent = editing ? "Save" : "Add";
    submit.disabled = !input.value.trim();
    help.textContent = editing ? "Enter to save or Escape to cancel." : "Press Enter to add. Select a tag to edit.";
    tags.forEach(({edit, remove}, i) => {
      edit.setAttribute("aria-pressed", String(editing === tags[i]));
      remove.setAttribute("aria-label", "Remove tag " + (i + 1));
    });
    publish({count:tags.length, editing:!!editing}, tags.length === 1 ? "1 tag" : tags.length + " tags", changed);
  }
  function reset() {
    editing = null;
    input.value = "";
    input.focus();
  }
  function add(text) {
    const chip = part(chips, "div", "chip");
    const tag = {text, chip};
    tag.edit = button(chip, "edit", text, () => {
      editing = tag;
      input.value = tag.text;
      input.focus();
      input.select();
      refresh();
    });
    tag.remove = button(chip, "remove", "×", () => {
      const index = tags.indexOf(tag);
      if (index < 0) return;
      tags.splice(index, 1);
      chip.remove();
      if (editing === tag) reset();
      (tags[index]?.remove ?? input).focus();
      refresh(true);
    });
    tags.push(tag);
  }
  function exists(text) {
    return tags.some(t => t !== editing && t.text.toLowerCase() === text.toLowerCase());
  }
  function commit() {
    const text = input.value.trim();
    if (!text) return;
    if (exists(text)) {
      help.textContent = "This tag already exists.";
      input.focus();
      return;
    }
    const changed = editing?.text !== text;
    if (editing) {
      editing.text = text;
      editing.edit.textContent = text;
    } else add(text);
    reset();
    refresh(changed);
  }
  input.addEventListener("input", () => { submit.disabled = !input.value.trim(); }, {signal});
  input.addEventListener("keydown", e => {
    if (e.isComposing) return;
    if (e.key === "Enter") {
      e.preventDefault();
      commit();
    } else if (e.key === "Escape") {
      e.preventDefault();
      reset();
      refresh();
    } else if (e.key === "Backspace" && !input.value && !editing) {
      tags.at(-1)?.remove.focus();
    }
  }, {signal});
  for (const item of value) {
    const text = item.trim();
    if (text && !exists(text)) add(text);
  }
  refresh();
  return instance;
}

/** Toggle buttons support native Space/Enter and roving arrow-key focus. */
export function mountMultiSelect(host, {label = "Filters", options = [], value = [], onChange} = {}) {
  const items = [...new Set(options)];
  const selected = new Set(items.filter(item => value.includes(item)));
  const {root, button, publish, signal, instance} =
    card(host, "multi-select", label, () => items.filter(item => selected.has(item)), onChange);
  const group = part(root, "div", "filters", "", "gk-row gk-gap-2");
  group.setAttribute("role", "toolbar");
  group.setAttribute("aria-label", label);
  const buttons = items.map(item => button(group, "toggle", item, () => {
    if (selected.has(item)) selected.delete(item);
    else selected.add(item);
    refresh(true);
  }));
  const footer = part(root, "div", "footer", "", "gk-row gk-between gk-gap-2");
  part(footer, "small", "hint", "Use arrows to move and Space to toggle.");
  const clear = button(footer, "clear", "Clear", () => {
    selected.clear();
    buttons[0]?.focus();
    refresh(true);
  });
  function rove(i) {
    buttons.forEach((b, index) => { b.tabIndex = index === i ? 0 : -1; });
  }
  group.addEventListener("focusin", e => rove(buttons.indexOf(e.target)), {signal});
  group.addEventListener("keydown", e => {
    const i = buttons.indexOf(e.target), n = buttons.length;
    const next = {ArrowLeft:(i+n-1)%n, ArrowRight:(i+1)%n, ArrowDown:(i+1)%n,
      ArrowUp:(i+n-1)%n, Home:0, End:n-1}[e.key];
    if (i >= 0 && Number.isInteger(next)) {
      e.preventDefault();
      buttons[next].focus();
    }
  }, {signal});
  function refresh(changed = false) {
    buttons.forEach((b, i) => b.setAttribute("aria-pressed", String(selected.has(items[i]))));
    clear.disabled = !selected.size;
    publish({count:selected.size, total:items.length}, selected.size + " selected", changed);
  }
  rove(0);
  refresh();
  return instance;
}

export function mountChoices(host) {
  const tags = mountTagInput(host, {label:"Project tags", value:["Design", "Release"]});
  const filters = mountMultiSelect(host, {label:"Issue status",
    options:["Backlog", "In progress", "In review", "Blocked", "Done"], value:["In progress", "In review"]});
  return {destroy() { tags.destroy(); filters.destroy(); }};
}
