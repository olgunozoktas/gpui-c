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
export function mountProjects(host, {id = "projects", projects = [], onOpen} = {}) {
  if (!valid(id) || !Array.isArray(projects) || typeof onOpen !== "function")
    throw new TypeError("Expected a public scope, projects and onOpen handler");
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
  function arrange(changed) {
    rows.sort(compare);
    if (changed) {
      const next = rows[rows.indexOf(changed) + 1]?.item ?? null;
      if (changed.item.nextSibling !== next) items.insertBefore(changed.item, next);
      changed.pin.focus();
      return;
    }
    let cursor = items.firstChild;
    for (const {item} of rows) {
      if (item !== cursor) items.insertBefore(item, cursor);
      else cursor = cursor.nextSibling;
    }
  }
  for (const row of rows) {
    const {key, name, status, index} = row;
    const item = row.item = node("li");
    item.dataset.project = key;
    item.dataset.status = status;
    item.dataset.art = String(index % 6);
    const open = control("button", "open:" + key, name, "open");
    open.setAttribute("aria-description", statuses[status]);
    const pin = row.pin = control("button", "pin:" + key, "Pin " + name, "pin");
    pin.append(icon("M9 3h11l-2 3v5l3 4H8l3-4V6zM14.5 15v6"));
    pin.setAttribute("aria-pressed", String(row.pinned));
    const cover = node("span");
    cover.setAttribute("aria-hidden", "true");
    open.append(cover, node("strong", name), node("small", statuses[status]));
    item.append(open, pin);
    const available = () => item.isConnected && items.contains(item) && !item.closest("[hidden],[inert]");
    listen(open, "click", () => { if (available()) onOpen(key); });
    listen(pin, "click", () => {
      if (!available()) return;
      row.pinned = !row.pinned;
      pin.setAttribute("aria-pressed", String(row.pinned));
      binding.refreshSubtree(pin);
      arrange(row);
    });
  }
  function update() {
    const query = search.value.trim().toLowerCase();
    const status = filter.value;
    let visible = 0;
    for (const row of rows) {
      const hide = (status !== "all" && status !== row.status) || !row.search.includes(query);
      if (row.item.hidden !== hide) row.item.hidden = hide;
      if (!hide) visible++;
    }
    const message = visible ? visible + (visible === 1 ? " project" : " projects") :
      rows.length ? "No matching projects" : "No projects yet";
    if (count.textContent !== message) count.textContent = message;
    reset.hidden = !!visible || !rows.length;
  }
  listen(search, "input", update);
  listen(filter, "change", update);
  listen(sort, "change", () => arrange());
  listen(reset, "click", () => {
    search.value = "";
    filter.value = "all";
    update();
    binding.refreshSubtree(search);
    binding.refreshSubtree(filter);
    search.focus();
  });
  arrange();
  update();
  mounts.get(host)?.destroy();
  host.replaceChildren(root);
  const binding = connectControls(root);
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
