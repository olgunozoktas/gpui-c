import {connectControls, controlAvailability, inspectControl} from "./agent.js?v=d1d33a00f79d5803a8d877bb";

const mounts = new WeakMap();
const valid = key => typeof key === "string" && /^[a-z][a-z0-9-]{0,47}$/.test(key);
const statuses = {active:"Active", paused:"Paused", complete:"Complete"};
function node(tag, text) {
  const el = document.createElement(tag);
  if (text !== undefined) el.textContent = text;
  return el;
}
function icon(path) {
  const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
  const shape = document.createElementNS(svg.namespaceURI, "path");
  shape.setAttribute("d", path);
  svg.setAttribute("viewBox", "0 0 24 24");
  svg.setAttribute("aria-hidden", "true");
  svg.append(shape);
  return svg;
}

// The caller supplies public opaque keys and records in most-recent-first order.
export function mountProjects(host, {id = "projects", projects = [], pageSize, onOpen} = {}) {
  if (!valid(id) || !Array.isArray(projects) || typeof onOpen !== "function")
    throw new TypeError("Expected a public scope, projects and onOpen handler");
  const paged = pageSize !== undefined;
  if (paged && (!Number.isSafeInteger(pageSize) || pageSize < 1))
    throw new RangeError("Expected a positive page size");
  const keys = new Set();
  const rows = [];
  for (const {key, name, status, pinned = false} of projects) {
    if (!valid(key) || keys.has(key) || typeof name !== "string" || !name.trim() ||
        typeof status !== "string" || !Object.hasOwn(statuses, status) || typeof pinned !== "boolean")
      throw new RangeError("Invalid project or duplicate key");
    keys.add(key);
    rows.push({key, name, status, pinned, index:rows.length, search:name.toLowerCase()});
  }
  const root = node("section");
  root.className = "gk-projects";
  root.dataset.gpuiScope = id;
  root.dataset.gpuiComponent = "projects";
  root.setAttribute("aria-label", "Project browser");
  const controller = new AbortController();
  const listen = (el, type, fn) => el.addEventListener(type, fn, {signal:controller.signal});
  const fixed = new Map();
  const cardsByKey = new Map();
  function control(tag, key, label, action) {
    const el = node(tag);
    el.dataset.gpuiId = id + ":" + key;
    el.dataset.gpuiAction = action;
    if (action !== "pin" && action !== "open") fixed.set(el.dataset.gpuiId, {el, action});
    el.setAttribute("aria-label", label);
    if (tag === "button") el.type = "button";
    return el;
  }
  function select(key, label, values) {
    const el = control("select", key, label, "set");
    for (const [value, text] of Object.entries(values)) el.add(new Option(text, value));
    return el;
  }
  const tools = node("div");
  const field = node("label");
  const search = control("input", "search", "Search projects", "set");
  search.type = "search";
  search.placeholder = "Search projects";
  field.append(icon("M18 10a8 8 0 1 1-16 0 8 8 0 0 1 16 0M16 16l6 6"), search);
  const filter = select("status", "Project status", {all:"All statuses", ...statuses});
  const sort = select("sort", "Sort projects", {recent:"Recent", name:"Name"});
  const modes = node("div");
  const grid = control("button", "grid", "Grid", "activate");
  const list = control("button", "list", "List", "activate");
  grid.append(icon("M3 3h7v7H3zM14 3h7v7h-7zM3 14h7v7H3zM14 14h7v7h-7z"));
  list.append(icon("M9 5h12M9 12h12M9 19h12M3 5h1M3 12h1M3 19h1"));
  modes.append(grid, list);
  tools.append(field, filter, sort, modes);
  const count = node("output");
  count.setAttribute("aria-live", "polite");
  const items = node("ul");
  const reset = control("button", "reset", "Reset filters", "reset");
  reset.textContent = "Reset filters";
  root.append(tools, count, reset, items);
  function view(mode) {
    root.dataset.view = mode;
    grid.setAttribute("aria-pressed", String(mode === "grid"));
    list.setAttribute("aria-pressed", String(mode === "list"));
  }
  view("grid");
  listen(grid, "click", () => { if (available(modes, grid)) view("grid"); });
  listen(list, "click", () => { if (available(modes, list)) view("list"); });
  const collator = new Intl.Collator(undefined, {numeric:true, sensitivity:"base"});
  function compare(a, b) {
    return b.pinned - a.pinned || (sort.value === "name" && collator.compare(a.name, b.name)) || a.index - b.index;
  }
  let binding;
  let matches = rows;
  let page = 0;
  let mounted = [];
  const owners = new WeakMap();
  let draftRevision = 0;
  let pager, end, positionText, entry, jump, error;
  const steps = [];
  function available(nav, el) {
    return el.isConnected && root.contains(nav) && nav.contains(el) &&
      controlAvailability(el)?.disabled === false;
  }
  function step(nav, delta, suffix = "") {
    const key = (delta < 0 ? "previous" : "next") + suffix;
    const label = (delta < 0 ? "Previous" : "Next") + (suffix ? " projects" : " page");
    const button = control("button", key, label, key);
    button.append(icon(delta < 0 ? "M15 5l-7 7 7 7" : "M9 5l7 7-7 7"));
    nav.append(button);
    steps.push({button, delta});
    listen(button, "click", () => {
      if (available(nav, button)) navigate(page + delta);
    });
  }
  function navigate(target) {
    if (target < 0 || target * pageSize >= matches.length) return;
    renderPage(target);
    mounted[0].open.focus();
  }
  function clearError() {
    entry.removeAttribute("aria-invalid");
    entry.removeAttribute("aria-describedby");
    error.textContent = "";
    error.hidden = true;
    binding?.refreshSubtree(entry);
  }
  function restorePage() {
    entry.value = matches.length ? String(page + 1) : "";
    clearError();
  }
  function commitPage() {
    if (!available(pager, entry) || !available(pager, jump)) return;
    const limit = Math.ceil(matches.length / pageSize);
    const value = Number(entry.value);
    if (!/^[0-9]+$/.test(entry.value) || value < 1 || value > limit) {
      error.hidden = false;
      error.textContent = "Enter a page from 1 to " + limit + ".";
      entry.setAttribute("aria-invalid", "true");
      entry.setAttribute("aria-describedby", error.id);
      binding.refreshSubtree(entry);
      entry.focus();
      entry.select();
      return;
    }
    navigate(value - 1);
  }
  if (paged) {
    pager = node("nav");
    pager.setAttribute("aria-label", "Project pages");
    count.replaceWith(pager);
    pager.append(count);
    entry = control("input", "page", "Page number", "set");
    entry.type = "text";
    entry.inputMode = "numeric";
    entry.autocomplete = "off";
    entry.enterKeyHint = "go";
    jump = control("button", "jump", "Go to page", "jump");
    jump.textContent = "Go";
    const group = node("div");
    group.append(node("span", "Page"), entry, jump);
    pager.append(group);
    step(pager, -1);
    step(pager, 1);
    error = node("span");
    error.id = "gk-" + id + "-page-error";
    error.setAttribute("role", "alert");
    pager.append(error);
    listen(entry, "input", () => {
      draftRevision++;
      clearError();
    });
    listen(entry, "focus", () => entry.select());
    listen(entry, "keydown", event => {
      if (event.isComposing || !["Escape", "Enter"].includes(event.key)) return;
      event.preventDefault();
      if (event.key === "Escape") restorePage();
      else commitPage();
    });
    listen(jump, "click", commitPage);
    end = node("nav");
    end.setAttribute("aria-label", "End of project list");
    step(end, -1, "-end");
    positionText = node("span");
    end.append(positionText);
    step(end, 1, "-end");
    root.append(end);
  }
  function current(row) {
    return row?.item && items.children[row.slot] === row.item && row.item.dataset.project === row.key &&
      owners.get(row.item) === row;
  }
  function createCard(row) {
    const {key, name, status, index} = row;
    const item = row.item = node("li");
    item.dataset.project = key;
    item.dataset.status = status;
    item.dataset.art = String(index % 6);
    const open = row.open = control("button", "open:" + key, name, "open");
    open.setAttribute("aria-description", statuses[status]);
    const pin = row.pin = control("button", "pin:" + key, "Pin " + name, "pin");
    pin.append(icon("M9 3h11l-2 3v5l3 4H8l3-4V6zM14.5 15v6"));
    pin.setAttribute("aria-pressed", String(row.pinned));
    const cover = node("span");
    cover.setAttribute("aria-hidden", "true");
    open.append(cover, node("strong", name), node("small", statuses[status]));
    item.append(open, pin);
    owners.set(item, row);
    cardsByKey.set(key, row);
  }
  // Delegate to the live list so visiting every page never registers a
  // growing set of listeners on the mount's AbortSignal.
  listen(items, "click", event => {
    const button = event.target.closest("button");
    const row = owners.get(button?.parentElement);
    if (!current(row) || !button.isConnected || !root.contains(items) || controlAvailability(button)?.disabled !== false) return;
    if (button === row.open) onOpen(row.key);
    else if (button === row.pin) {
      row.pinned = !row.pinned;
      button.setAttribute("aria-pressed", String(row.pinned));
      binding.refreshSubtree(button);
      rows.sort(compare);
      if (paged) {
        if (matches !== rows) matches.sort(compare);
        renderPage(Math.floor(matches.indexOf(row) / pageSize));
      } else {
        for (let i = 0; i < rows.length; i++) rows[i].slot = i;
        const after = rows[row.slot + 1]?.item ?? null;
        if (row.item.nextSibling !== after) items.insertBefore(row.item, after);
      }
      button.focus();
    }
  });
  function reconcile(cards) {
    let cursor = items.firstChild;
    let slot = 0;
    for (const row of cards) {
      row.slot = slot++;
      if (!row.item) createCard(row);
      if (row.item !== cursor) {
        items.insertBefore(row.item, cursor);
        binding?.refreshSubtree(row.item);
      } else cursor = cursor.nextSibling;
    }
  }
  function renderPage(index, keepDraft = false) {
    const total = matches.length;
    const pages = Math.ceil(total / pageSize);
    page = Math.max(0, Math.min(index, pages - 1));
    const start = page * pageSize;
    const cards = matches.slice(start, start + pageSize);
    const keep = new Set(cards);
    for (const row of mounted) {
      if (keep.has(row)) continue;
      owners.delete(row.item);
      cardsByKey.delete(row.key);
      row.item.remove();
      row.item = row.open = row.pin = null;
    }
    mounted = cards;
    reconcile(cards);
    const position = pages ? page + 1 : 0;
    root.dataset.page = position;
    root.dataset.pages = pages;
    end.hidden = pages < 2;
    positionText.textContent = "Page " + position + " of " + pages;
    entry.disabled = jump.disabled = pages < 2;
    for (const {button, delta} of steps)
      button.disabled = delta < 0 ? page === 0 : position >= pages;
    for (const el of [entry, jump, ...steps.map(step => step.button)]) {
      el.dataset.page = position;
      el.dataset.pages = pages;
      if (el !== entry) binding?.refreshSubtree(el);
    }
    if (!keepDraft || entry.disabled) restorePage();
    summary(total, pages ? " · Page " + position + " of " + pages : "");
  }
  function summary(visible, suffix = "") {
    root.dataset.gpuiState = JSON.stringify({total:rows.length, matches:visible});
    const message = visible ? visible + (visible === 1 ? " project" : " projects") + suffix :
      rows.length ? "No matching projects" : "No projects yet";
    if (count.textContent !== message) count.textContent = message;
    reset.hidden = !!visible || !rows.length;
  }
  function update({keepDraft = false} = {}) {
    const query = search.value.trim().toLowerCase();
    const status = filter.value;
    const match = row => (status === "all" || status === row.status) && row.search.includes(query);
    if (paged) {
      matches = query || status !== "all" ? rows.filter(match) : rows;
      renderPage(0, keepDraft);
      return;
    }
    let visible = 0;
    for (const row of rows) {
      const hide = !match(row);
      if (row.item.hidden !== hide) row.item.hidden = hide;
      if (!hide) visible++;
    }
    summary(visible);
  }
  listen(search, "input", update);
  listen(filter, "change", update);
  listen(sort, "change", () => {
    rows.sort(compare);
    if (paged) update();
    else reconcile(rows);
  });
  listen(reset, "click", () => {
    if (!available(root, reset)) return;
    search.value = "";
    filter.value = "all";
    update();
    binding.refreshSubtree(search);
    binding.refreshSubtree(filter);
    search.focus();
  });
  rows.sort(compare);
  if (!paged) reconcile(rows);
  update();
  for (const target of fixed.values()) target.parent = target.el.parentNode;
  mounts.get(host)?.destroy();
  host.replaceChildren(root);
  binding = connectControls(root);
  // Native reset changes inputs without input/change events. Wait for the
  // default action, then read live controls so newer edits take precedence.
  const form = search.form;
  if (form) form.addEventListener("reset", event => {
    if (event.target !== form) return;
    const revision = draftRevision;
    setTimeout(() => {
      if (event.defaultPrevented || controller.signal.aborted || !root.isConnected ||
          !host.contains(root) || search.form !== form || filter.form !== form ||
          sort.form !== form || (entry && entry.form !== form)) return;
      rows.sort(compare);
      if (!paged) reconcile(rows);
      update({keepDraft:revision !== draftRevision});
    }, 0);
  }, {capture:true, signal:controller.signal});
  function inspect(controlId, options) {
    if (typeof controlId !== "string" || mounts.get(host) !== api || root.parentNode !== host) return null;
    const target = fixed.get(controlId);
    if (target) {
      if (target.el.parentNode !== target.parent) return null;
      return inspectControl(root, target.el, controlId, target.action, options);
    }
    const [scope, action, key, extra] = controlId.split(":", 4);
    if (scope !== id || !key || extra !== undefined) return null;
    if (action !== "open" && action !== "pin") return null;
    const row = cardsByKey.get(key);
    if (!current(row)) return null;
    const el = row[action];
    if (el.parentNode !== row.item) return null;
    return inspectControl(root, el, controlId, action, options);
  }

  const api = {root, inspect, destroy() {
    if (mounts.get(host) !== api) return;
    controller.abort();
    search.value = "";
    if (entry) entry.value = "";
    binding.destroy();
    cardsByKey.clear();
    root.remove();
    mounts.delete(host);
  }};
  mounts.set(host, api);
  return api;
}
