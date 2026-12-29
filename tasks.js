import {connectControls} from "./agent.js";

const mounts = new WeakMap();
const stages = {todo:"To do", doing:"In progress", done:"Done"};
const validKey = key => typeof key === "string" && /^[a-z][a-z0-9-]{0,47}$/.test(key);
const validTitle = title => typeof title === "string" && title.trim().length > 0 &&
  title.trim().length <= 120 && !/[\r\n]/.test(title);

function node(tag, text) {
  const element = document.createElement(tag);
  if (text !== undefined) element.textContent = text;
  return element;
}

function icon(path) {
  const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
  const line = document.createElementNS(svg.namespaceURI, "path");
  svg.setAttribute("viewBox", "0 0 24 24");
  svg.setAttribute("aria-hidden", "true");
  line.setAttribute("d", path);
  svg.append(line);
  return svg;
}

/** Local board. Keys are public slugs, committed titles are visible plain text. */
export function mountTasks(host, {id = "tasks", tasks = []} = {}) {
  if (!validKey(id) || !Array.isArray(tasks)) throw new TypeError("Invalid board");
  const records = new Map();
  for (const {key, title, status} of tasks) {
    if (!validKey(key) || records.has(key) || !validTitle(title) ||
        typeof status !== "string" || !Object.hasOwn(stages, status))
      throw new RangeError("Invalid task or duplicate key");
    records.set(key, {key, title:title.trim(), status});
  }
  const initialKeys = new Set(records.keys());
  const root = node("section");
  root.className = "gk-tasks";
  root.dataset.gpuiScope = id;
  root.setAttribute("aria-label", "Task board");
  const controller = new AbortController();
  function listen(el, type, handler) {
    el.addEventListener(type, handler, {signal:controller.signal});
  }
  function control(tag, action, key = "") {
    const el = node(tag);
    el.dataset.gpuiId = id + ":" + action + (key ? ":" + key : "");
    el.dataset.gpuiAction = action;
    if (tag === "button") el.type = "button";
    // Keep controls independent from a surrounding application's form.
    el.setAttribute("form", "");
    return el;
  }
  function usable(el) {
    return el?.isConnected && host.contains(root) && root.contains(el) &&
      !el.closest("[hidden],[inert],:disabled");
  }
  const editor = node("div");
  editor.className = "gk-task-editor";
  editor.hidden = true;
  const label = node("label");
  const caption = node("strong");
  const input = control("input", "set");
  input.type = "text";
  input.dir = "auto";
  input.autocomplete = "off";
  input.placeholder = "Task title";
  label.append(caption, input);
  const error = node("span");
  error.dir = "auto";
  error.id = "gk:" + id + ":error";
  error.setAttribute("role", "alert");
  error.hidden = true;
  const save = control("button", "save");
  save.textContent = "Save";
  const cancel = control("button", "cancel");
  cancel.textContent = "Cancel";
  editor.append(label, error, cancel, save);

  const board = node("fieldset");
  board.setAttribute("aria-label", "Tasks by status");
  const bar = node("div");
  bar.className = "gk-task-summary";
  const progress = node("progress");
  progress.setAttribute("aria-label", "Tasks completed");
  const total = node("strong");
  total.dir = "auto";
  const undo = control("button", "undo");
  undo.append(icon("M9 5 3 11l6 6M3 11h11a6 6 0 0 1 6 6v2"), "Undo");
  undo.hidden = undo.disabled = true;
  bar.append(total, progress, undo);
  const message = node("div");
  message.dir = "auto";
  message.setAttribute("role", "status");
  const lanes = node("div");
  lanes.className = "gk-task-lanes";
  board.append(bar, message, lanes);
  root.append(editor, board);
  const columns = new Map();
  for (const [status, name] of Object.entries(stages)) {
    const section = node("section");
    section.dataset.column = status;
    section.setAttribute("aria-label", name);
    const heading = node("div");
    const count = node("span");
    heading.append(node("strong", name), count);
    const list = node("ul");
    const add = control("button", "add", status);
    add.setAttribute("aria-label", "Add task to " + name);
    add.append(icon("M12 5v14M5 12h14"), "Add task");
    section.append(heading, list, add);
    lanes.append(section);
    columns.set(status, {list, count, add});
    listen(add, "click", () => begin(add, status));
  }

  let sequence = 0;
  let draft = null;
  let removed = null;
  const owners = new WeakMap();
  function card(record) {
    const {key, title, status} = record;
    const item = record.item = node("li");
    item.dataset.task = key;
    const edit = record.edit = control("button", "edit", key);
    edit.id = "gk:" + id + ":title:" + key;
    edit.dir = "auto";
    edit.textContent = title;
    edit.title = "Edit task";
    edit.setAttribute("aria-description", "Edit task");
    const move = record.move = control("select", "move", key);
    for (const [value, name] of Object.entries(stages)) move.add(new Option(name, value));
    move.value = status;
    const del = record.del = control("button", "delete", key);
    del.append(icon("M4 6h16M9 6V3h6v3M6 6l1 15h10l1-15M10 10v7M14 10v7"));
    for (const [el, name] of [[move, "Move"], [del, "Delete"]]) {
      el.setAttribute("aria-label", name);
      el.setAttribute("aria-describedby", edit.id);
    }
    item.append(edit, move, del);
    owners.set(item, record);
    return item;
  }
  function refresh(text) {
    for (const {list, count} of columns.values()) {
      const n = String(list.childElementCount);
      if (count.textContent !== n) {
        count.textContent = n;
        list.classList.toggle("gk-task-long", list.childElementCount > 96);
      }
    }
    const done = columns.get("done").list.childElementCount;
    progress.max = records.size || 1;
    progress.value = done;
    total.textContent = done + " of " + records.size + " complete";
    message.textContent = text;
  }
  function clearError() {
    error.hidden = true;
    error.textContent = "";
    input.removeAttribute("aria-invalid");
    input.removeAttribute("aria-describedby");
  }
  function begin(source, status, record = null) {
    if (!usable(source) || draft) return;
    draft = {source, status, record};
    caption.textContent = record ? "Edit task" : "New task · " + stages[status];
    input.value = record?.title ?? "";
    board.disabled = true;
    editor.hidden = false;
    binding.refresh();
    input.focus();
    input.select();
  }
  function finish(target, text) {
    draft = null;
    input.value = "";
    clearError();
    editor.hidden = true;
    board.disabled = false;
    refresh(text);
    binding.refresh();
    target.focus();
  }
  function commit() {
    if (!draft || !usable(save) || !usable(input)) return;
    if (!validTitle(input.value)) {
      error.hidden = false;
      error.textContent = "Enter a title of 1 to 120 characters.";
      input.setAttribute("aria-invalid", "true");
      input.setAttribute("aria-describedby", error.id);
      binding.refreshSubtree(input);
      input.focus();
      return;
    }
    const title = input.value.trim();
    const {record, status} = draft;
    if (record) {
      record.title = record.edit.textContent = title;
      finish(record.edit, "Task updated");
    } else {
      let key;
      do { key = "local-" + ++sequence; } while (initialKeys.has(key));
      const created = {key, title, status};
      records.set(key, created);
      columns.get(status).list.append(card(created));
      finish(created.edit, "Task added");
    }
  }
  function discard() {
    if (draft && usable(cancel)) finish(draft.source, "Edit cancelled");
  }
  listen(input, "input", () => {
    if (error.hidden) return;
    clearError();
    binding.refreshSubtree(input);
  });
  listen(input, "keydown", event => {
    if (!usable(input) || event.isComposing || !["Escape","Enter"].includes(event.key)) return;
    event.preventDefault();
    if (event.key === "Escape") discard();
    else commit();
  });
  listen(save, "click", commit);
  listen(cancel, "click", discard);
  listen(lanes, "change", event => {
    const move = event.target;
    const record = owners.get(move.parentElement);
    if (!record || record.move !== move) return;
    const status = move.value;
    if (!usable(move) || draft || !columns.has(status)) {
      move.value = record.status;
      binding.refreshSubtree(move);
      return;
    }
    if (record.status === status) return;
    record.status = status;
    columns.get(status).list.append(record.item);
    refresh("Moved to " + stages[status]);
    move.focus();
  });
  listen(lanes, "click", event => {
    const button = event.target.closest("button");
    const record = owners.get(button?.parentElement);
    if (!record || draft || !usable(button)) return;
    if (button === record.edit) begin(button, record.status, record);
    if (button !== record.del) return;
    const {key, title, status, item} = record;
    removed = {key, title, status, next:item.nextElementSibling?.dataset.task};
    owners.delete(item);
    records.delete(key);
    item.remove();
    undo.hidden = undo.disabled = false;
    refresh("Task deleted");
    binding.refreshSubtree(undo);
    undo.focus();
  });
  listen(undo, "click", () => {
    if (!removed || draft || !usable(undo)) return;
    const {key, title, status, next} = removed;
    removed = null;
    const restored = {key, title, status};
    const after = records.get(next);
    columns.get(status).list.insertBefore(card(restored), after?.status === status ? after.item : null);
    records.set(key, restored);
    undo.hidden = undo.disabled = true;
    refresh("Task restored");
    binding.refreshSubtree(restored.item);
    binding.refreshSubtree(undo);
    restored.edit.focus();
  });
  for (const record of records.values()) columns.get(record.status).list.append(card(record));
  refresh("");
  mounts.get(host)?.destroy();
  host.replaceChildren(root);
  const binding = connectControls(root);
  const api = {root, destroy() {
    if (mounts.get(host) !== api) return;
    controller.abort();
    binding.destroy();
    input.value = "";
    removed = draft = null;
    records.clear();
    root.remove();
    mounts.delete(host);
  }};
  mounts.set(host, api);
  return api;
}
