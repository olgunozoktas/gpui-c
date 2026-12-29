import {connectControls} from "./agent.js";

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
  root.setAttribute("aria-label", "Project browser");
  const controller = new AbortController();
  const listen = (el, type, fn) => el.addEventListener(type, fn, {signal:controller.signal});
  function control(tag, key, label, action) {
    const el = node(tag);
    el.dataset.gpuiId = id + ":" + key;
    el.dataset.gpuiAction = action;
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
  listen(grid, "click", () => view("grid"));
  listen(list, "click", () => view("list"));
  const collator = new Intl.Collator(undefined, {numeric:true, sensitivity:"base"});
  function compare(a, b) {
    return b.pinned - a.pinned || (sort.value === "name" && collator.compare(a.name, b.name)) || a.index - b.index;
  }
  let binding;
  let matches = rows;
  let page = 0;
  let mounted = [];
  const owners = new WeakMap();
  let pager, previous, next;
  if (paged) {
    pager = node("nav");
    pager.setAttribute("aria-label", "Project pages");
    previous = control("button", "previous", "Previous page", "previous");
    next = control("button", "next", "Next page", "next");
    previous.append(icon("M15 5l-7 7 7 7"));
    next.append(icon("M9 5l7 7-7 7"));
    count.replaceWith(pager);
    pager.append(count, previous, next);
    listen(previous, "click", () => navigate(-1));
    listen(next, "click", () => navigate(1));
  }
  function navigate(delta) {
    const target = page + delta;
    const button = delta < 0 ? previous : next;
    if (!button.isConnected || !root.contains(pager) || !pager.contains(button) ||
        button.closest("[hidden],[inert],:disabled") ||
        target < 0 || target * pageSize >= matches.length) return;
    renderPage(target);
    mounted[0].open.focus();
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
  }
  // Delegate to the live list so visiting every page never registers a
  // growing set of listeners on the mount's AbortSignal.
  listen(items, "click", event => {
    const button = event.target.closest("button");
    const row = owners.get(button?.parentElement);
    if (!row || !button.isConnected || !root.contains(items) || button.closest("[hidden],[inert],:disabled")) return;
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
        const after = rows[rows.indexOf(row) + 1]?.item ?? null;
        if (row.item.nextSibling !== after) items.insertBefore(row.item, after);
      }
      button.focus();
    }
  });
  function reconcile(cards) {
    let cursor = items.firstChild;
    for (const row of cards) {
      if (!row.item) createCard(row);
      if (row.item !== cursor) {
        items.insertBefore(row.item, cursor);
        binding?.refreshSubtree(row.item);
      } else cursor = cursor.nextSibling;
    }
  }
  function renderPage(index) {
    const total = matches.length;
    const pages = Math.ceil(total / pageSize);
    page = Math.max(0, Math.min(index, pages - 1));
    const start = page * pageSize;
    const cards = matches.slice(start, start + pageSize);
    const keep = new Set(cards);
    for (const row of mounted) {
      if (keep.has(row)) continue;
      owners.delete(row.item);
      row.item.remove();
      row.item = row.open = row.pin = null;
    }
    mounted = cards;
    reconcile(cards);
    const position = pages ? page + 1 : 0;
    root.dataset.page = position;
    root.dataset.pages = pages;
    previous.disabled = page === 0;
    next.disabled = position >= pages;
    for (const button of [previous, next]) {
      button.dataset.page = position;
      button.dataset.pages = pages;
      binding?.refreshSubtree(button);
    }
    summary(total, pages ? " · Page " + position + " of " + pages : "");
  }
  function summary(visible, suffix = "") {
    const message = visible ? visible + (visible === 1 ? " project" : " projects") + suffix :
      rows.length ? "No matching projects" : "No projects yet";
    if (count.textContent !== message) count.textContent = message;
    reset.hidden = !!visible || !rows.length;
  }
  function update() {
    const query = search.value.trim().toLowerCase();
    const status = filter.value;
    const match = row => (status === "all" || status === row.status) && row.search.includes(query);
    if (paged) {
      matches = query || status !== "all" ? rows.filter(match) : rows;
      renderPage(0);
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
  mounts.get(host)?.destroy();
  host.replaceChildren(root);
  binding = connectControls(root);
  const api = {root, destroy() {
    if (mounts.get(host) !== api) return;
    controller.abort();
    search.value = "";
    binding.destroy();
    root.remove();
    mounts.delete(host);
  }};
  mounts.set(host, api);
  return api;
}
