import {connectControls, publishFieldError, controlAvailability, inspectControl} from "./agent.js?v=d1d33a00f79d5803a8d877bb";

const mounts = new WeakMap();
const stages = {todo:"To do", doing:"In progress", done:"Done"};
const validKey = key => typeof key === "string" && /^[a-z][a-z0-9-]{0,47}$/.test(key);
function taskTitle(value) {
  if (typeof value !== "string" || /[\r\n]/.test(value)) return null;
  const title = value.trim();
  return title.length <= 120 ? title : null;
}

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
export function mountTasks(host, {id = "tasks", tasks = [], pageSize} = {}) {
  if (!validKey(id) || !Array.isArray(tasks)) throw new TypeError("Invalid board");
  const paged = pageSize !== undefined;
  if (paged && (!Number.isSafeInteger(pageSize) || pageSize < 1))
    throw new RangeError("Expected a positive page size");
  const records = new Map();
  const groups = {todo:[], doing:[], done:[]};
  for (const {key, title:rawTitle, status} of tasks) {
    const title = taskTitle(rawTitle);
    if (!validKey(key) || !title || typeof status !== "string" || !Object.hasOwn(groups, status))
      throw new RangeError("Invalid task or duplicate key");
    const record = {key, title, status, slot:groups[status].length};
    // The map is private until validation completes. A duplicate aborts
    // this mount before the existing board is touched.
    const size = records.size;
    records.set(key, record);
    if (records.size === size) throw new RangeError("Invalid task or duplicate key");
    groups[status].push(record);
  }
  // Limit the optional index to 2 MiB, independently of public key size.
  const limit = Math.min(records.size, 2 ** 24);
  let occupied = null;
  const retired = new Set();
  const root = node("section");
  root.className = "gk-tasks";
  root.dataset.gpuiScope = id;
  root.dataset.gpuiComponent = "tasks";
  root.setAttribute("aria-label", "Task board");
  const controller = new AbortController();
  function listen(el, type, handler) {
    el.addEventListener(type, handler, {signal:controller.signal});
  }
  const fixed = new Map();
  function control(tag, action, key = "") {
    const el = node(tag);
    el.dataset.gpuiId = id + ":" + action + (key ? ":" + key : "");
    el.dataset.gpuiAction = action;
    if (action !== "edit" && action !== "delete" && action !== "move")
      fixed.set(el.dataset.gpuiId, {el, action});
    if (tag === "button") el.type = "button";
    // Keep controls independent from a surrounding application's form.
    el.setAttribute("form", "");
    return el;
  }
  function usable(el) {
    return el?.isConnected && host.contains(root) && root.contains(el) &&
      controlAvailability(el)?.disabled === false;
  }
  const editor = node("div");
  editor.className = "gk-task-editor";
  editor.hidden = true;
  const label = node("label");
  const caption = node("strong");
  const input = control("input", "set");
  input.type = "text";
  input.dataset.gpuiPart = "title";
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
  let binding;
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
    const lane = {list, count, section, rows:groups[status], page:0};
    columns.set(status, lane);
    if (paged) {
      const nav = lane.nav = node("nav");
      nav.setAttribute("aria-label", name + " pages");
      const position = lane.position = node("span");
      position.dir = "ltr";
      position.setAttribute("aria-live", "polite");
      function step(action, delta) {
        const button = control("button", action, status);
        button.setAttribute("aria-label", (delta < 0 ? "Previous" : "Next") + " page · " + name);
        button.append(icon(delta < 0 ? "M15 5l-7 7 7 7" : "M9 5l7 7-7 7"));
        listen(button, "click", () => {
          const target = lane.page + delta;
          if (draft || !usable(button) || !nav.contains(button) || !section.contains(nav) ||
              target < 0 || target * pageSize >= lane.rows.length) return;
          renderPage(lane, target);
          lane.rows[lane.page * pageSize].edit.focus();
        });
        return button;
      }
      lane.previous = step("previous", -1);
      lane.next = step("next", 1);
      nav.append(lane.previous, position, lane.next);
      section.insertBefore(nav, add);
    }
    listen(add, "click", () => begin(add, status));
  }

  let sequence = 0n;
  function reserve(key) {
    if (!key.startsWith("local-") || key.length > 14 || key[6] === "0") return;
    let n = 0;
    for (let i = 6; i < key.length; i++) {
      const digit = key.charCodeAt(i) - 48;
      if (digit < 0 || digit > 9) return;
      n = n * 10 + digit;
    }
    if (!n || n > limit) return false;
    occupied[(n - 1) >>> 5] |= 1 << ((n - 1) & 31);
    return true;
  }
  function nextKey() {
    // Ordinary and sparse IDs pay no indexing cost. Build only after
    // hitting a run of 32 reserved suffixes in one allocation.
    let collisions = 0;
    while (!occupied) {
      const key = "local-" + ++sequence;
      if (!records.has(key) && !retired.delete(key)) return key;
      if (++collisions === 32 && sequence < limit) {
        occupied = new Uint32Array(Math.ceil(limit / 32));
        for (const live of records.keys()) reserve(live);
        for (const deleted of retired) if (reserve(deleted)) retired.delete(deleted);
      }
    }
    // Bit i reserves local-(i+1) even after deletion. The cursor covers
    // every key generated since the index was built.
    let index = Number(sequence);
    while (index < limit) {
      const word = index >>> 5;
      const free = ~occupied[word] & (-1 << (index & 31));
      if (free) {
        index = word * 32 + 31 - Math.clz32(free & -free);
        if (index >= limit) break; // padding in the final word
        sequence = BigInt(index + 1);
        return "local-" + sequence;
      }
      index = (word + 1) * 32;
    }
    sequence = BigInt(limit);
    occupied = null;
    return nextKey(); // sequence >= limit, so the index cannot be rebuilt
  }

  let draft = null;
  let removed = null;
  const owners = new WeakMap();
  function current(record) {
    return record?.item && owners.get(record.item) === record &&
      record.item.dataset.task === record.key &&
      columns.get(record.status).list.children[paged ? record.slot % pageSize : record.slot] === record.item;
  }
  // One splice can shift an unseen card by one. Trust only object identity,
  // never a stale position or a public key reused after undo.
  function rowIndex(rows, record) {
    const i = record.slot;
    if (rows[i] === record) return i;
    if (i > 0 && rows[i - 1] === record) return i - 1;
    if (rows[i + 1] === record) return i + 1;
    return rows.indexOf(record);
  }
  // Only visible slots are authoritative after a splice.
  function numberRows(rows, start = 0, offset = 0) {
    for (let i = start; i < rows.length; i++) rows[i].slot = offset + i;
  }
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
  // A connected move keeps keyboard focus and avoids a nested blur callback.
  function place(list, item, before) {
    if (item.isConnected && typeof list.moveBefore === "function")
      list.moveBefore(item, before);
    else list.insertBefore(item, before);
  }
  // Page indexes are zero-based internally. Empty lanes publish 0 of 0.
  function renderPage(lane, index) {
    const {rows, list, section, previous, next, nav, position} = lane;
    const pages = Math.ceil(rows.length / pageSize);
    lane.page = Math.max(0, Math.min(index, pages - 1));
    const start = lane.page * pageSize;
    const shown = rows.slice(start, start + pageSize);
    numberRows(shown, 0, start);
    const keep = new Set(shown);
    for (const item of Array.from(list.children)) {
      const record = owners.get(item);
      if (keep.has(record)) continue;
      owners.delete(item);
      item.remove();
      if (record) record.item = record.edit = record.move = record.del = null;
    }
    let cursor = list.firstChild;
    for (const record of shown) {
      const item = record.item ?? card(record);
      if (item === cursor) cursor = cursor.nextSibling;
      else {
        place(list, item, cursor);
        binding?.refreshSubtree(item);
      }
    }
    list.classList.toggle("gk-task-long", shown.length > 96);
    const number = pages ? lane.page + 1 : 0;
    if (nav.hidden !== (pages < 2)) nav.hidden = pages < 2;
    const label = number + " / " + pages;
    if (position.textContent !== label) position.textContent = label;
    if (previous.disabled !== (number <= 1)) previous.disabled = number <= 1;
    if (next.disabled !== (number >= pages)) next.disabled = number >= pages;
    for (const el of [section, previous, next]) {
      if (el.dataset.page !== String(number)) el.dataset.page = number;
      if (el.dataset.pages !== String(pages)) el.dataset.pages = pages;
      if (el !== section) binding?.refreshSubtree(el);
    }
  }
  function insert(record, after) {
    const lane = columns.get(record.status);
    const successor = after ? rowIndex(lane.rows, after) : -1;
    const index = successor < 0 ? lane.rows.length : successor;
    lane.rows.splice(index, 0, record);
    if (paged) renderPage(lane, Math.floor(index / pageSize));
    else {
      numberRows(lane.rows, index);
      place(lane.list, record.item ?? card(record), successor < 0 ? null : after.item);
    }
  }
  function refresh(text) {
    for (const {list, count, rows} of columns.values()) {
      const n = String(rows.length);
      if (count.textContent !== n) count.textContent = n;
      if (!paged) list.classList.toggle("gk-task-long", list.childElementCount > 96);
    }
    const done = columns.get("done").rows.length;
    const state = JSON.stringify({total:records.size, done});
    if (root.dataset.gpuiState !== state) root.dataset.gpuiState = state;
    const max = records.size || 1;
    if (progress.getAttribute("max") !== String(max)) progress.max = max;
    if (progress.getAttribute("value") !== String(done)) progress.value = done;
    const summary = done + " of " + records.size + " complete";
    if (total.textContent !== summary) total.textContent = summary;
    message.textContent = text;
  }
  let titleCode = "";
  function publishTitleError(code) {
    if (titleCode === code) return;
    titleCode = code;
    error.hidden = !code;
    if (code) {
      publishFieldError(input, code);
      error.textContent = code === "required" ? "Enter a task title." :
        "Shorten the title. The limit is 120 UTF-16 units. Some emoji count as two or more.";
      input.setAttribute("aria-invalid", "true");
      input.setAttribute("aria-describedby", error.id);
    } else {
      publishFieldError(input, "");
      error.textContent = "";
      input.removeAttribute("aria-invalid");
      input.removeAttribute("aria-describedby");
    }
    binding.refreshSubtree(input);
  }
  function validateTitle() {
    const title = taskTitle(input.value);
    publishTitleError(title === null ? "too-long" : title ? "" : "required");
    return title;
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
    publishTitleError("");
    editor.hidden = true;
    board.disabled = false;
    refresh(text);
    binding.refresh();
    target.focus();
  }
  function commit() {
    if (!draft || !usable(save) || !usable(input)) return;
    const previous = titleCode;
    const title = validateTitle();
    if (!title) {
      // A host can change the value without an input event before retrying.
      if (previous === titleCode) binding.refreshSubtree(input);
      input.focus();
      return;
    }
    const {record, status} = draft;
    if (record) {
      record.title = record.edit.textContent = title;
      finish(record.edit, "Task updated");
    } else {
      const key = nextKey();
      const created = {key, title, status};
      records.set(key, created);
      insert(created);
      finish(created.edit, "Task added");
    }
  }
  function discard() {
    if (draft && usable(cancel)) finish(draft.source, "Edit cancelled");
  }
  listen(input, "input", () => {
    if (titleCode) validateTitle();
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
    if (!current(record) || record.move !== move) return;
    const status = move.value;
    const destination = columns.get(status);
    if (!usable(move) || draft || !destination || !usable(destination.list) ||
        destination.list.parentNode !== destination.section || destination.section.parentNode !== lanes) {
      move.value = record.status;
      binding.refreshSubtree(move);
      return;
    }
    if (record.status === status) return;
    const source = columns.get(record.status);
    const previousIndex = rowIndex(source.rows, record);
    if (previousIndex < 0) return;
    source.rows.splice(previousIndex, 1);
    if (!paged) numberRows(source.rows, previousIndex);
    record.status = status;
    // Move the live select before reconciling the source so focus and IDs survive.
    insert(record);
    // A fallback detach can run a host blur handler that replaces this board.
    if (mounts.get(host) !== api) return;
    if (paged) renderPage(source, source.page);
    refresh("Moved to " + stages[status]);
    // Preserved focus does not automatically follow the card on stacked lanes.
    if (move.getRootNode().activeElement === move)
      move.scrollIntoView({block:"nearest", inline:"nearest"});
    else move.focus();
  });
  listen(lanes, "click", event => {
    const button = event.target.closest("button");
    const record = owners.get(button?.parentElement);
    if (!current(record) || draft || !usable(button)) return;
    if (button === record.edit) begin(button, record.status, record);
    if (button !== record.del) return;
    const {key, title, status, item} = record;
    const lane = columns.get(status);
    const index = rowIndex(lane.rows, record);
    if (index < 0) return;
    lane.rows.splice(index, 1);
    if (!paged) numberRows(lane.rows, index);
    removed = {key, title, status, next:lane.rows[index]?.key};
    owners.delete(item);
    records.delete(key);
    // Only deleted, initially supplied IDs still ahead of the allocator
    // can collide. Keep them reserved even after Undo has been replaced.
    if (/^local-[1-9][0-9]*$/.test(key) && BigInt(key.slice(6)) > (occupied ? limit : sequence))
      retired.add(key);
    item.remove();
    if (paged) renderPage(lane, lane.page);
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
    insert(restored, after?.status === status ? after : null);
    records.set(key, restored);
    retired.delete(key);
    undo.hidden = undo.disabled = true;
    refresh("Task restored");
    binding.refreshSubtree(restored.item);
    binding.refreshSubtree(undo);
    restored.edit.focus();
  });
  for (const lane of columns.values()) {
    if (paged) renderPage(lane, 0);
    else {
      numberRows(lane.rows);
      for (const record of lane.rows) lane.list.append(card(record));
    }
  }
  refresh("");
  for (const target of fixed.values()) target.parent = target.el.parentNode;
  mounts.get(host)?.destroy();
  host.replaceChildren(root);
  binding = connectControls(root);
  function inspect(controlId, options) {
    if (typeof controlId !== "string" || mounts.get(host) !== api || root.parentNode !== host) return null;
    const target = fixed.get(controlId);
    if (target) {
      if (target.el.parentNode !== target.parent) return null;
      if (target.el === input && (input.form || label.parentNode !== editor || editor.parentNode !== root))
        return null;
      const state = inspectControl(root, target.el, controlId, target.action, options);
      if (state && target.el === input) state.invalid = !!titleCode;
      return state;
    }
    const [scope, action, key, extra] = controlId.split(":", 4);
    if (scope !== id || !key || extra !== undefined) return null;
    if (action !== "edit" && action !== "move" && action !== "delete") return null;
    const record = records.get(key);
    if (!current(record)) return null;
    const el = action === "delete" ? record.del : record[action];
    if (el.parentNode !== record.item) return null;
    return inspectControl(root, el, controlId, action, options);
  }

  // Resolve a known public key without visiting or allocating intervening pages.
  function reveal(key) {
    if (draft || mounts.get(host) !== api || root.parentNode !== host) return false;
    const record = records.get(key);
    if (!record) return false;
    const lane = columns.get(record.status);
    if (paged && !record.item) {
      // A move or deletion can shift an unseen row. Verify the hint by identity.
      const index = rowIndex(lane.rows, record);
      if (index < 0) return false;
      const page = Math.floor(index / pageSize);
      const step = page < lane.page ? lane.previous : lane.next;
      const direction = page < lane.page ? "previous" : "next";
      if (page === lane.page || !usable(lane.list) || !usable(step) || step.parentNode !== lane.nav ||
          lane.nav.parentNode !== lane.section || lane.list.parentNode !== lane.section ||
          step.dataset.gpuiId !== id + ":" + direction + ":" + record.status ||
          step.dataset.gpuiAction !== direction) return false;
      renderPage(lane, page);
    }
    const controlId = id + ":edit:" + key;
    const target = inspect(controlId);
    if (!target || target.disabled) return false;
    record.edit.focus();
    // Focus handlers can synchronously remount the board or start editing.
    const result = inspect(controlId);
    return !!result?.focused && !result.disabled;
  }

  function errors() {
    const controlId = id + ":set";
    return titleCode && inspect(controlId)?.invalid ? [{id:controlId, code:titleCode}] : [];
  }

  const api = {root, inspect, reveal, errors, destroy() {
    if (mounts.get(host) !== api) return;
    controller.abort();
    binding.destroy();
    publishFieldError(input, "");
    input.value = "";
    removed = draft = null;
    records.clear();
    retired.clear();
    occupied = null;
    columns.clear();
    root.remove();
    mounts.delete(host);
  }};
  mounts.set(host, api);
  return api;
}
