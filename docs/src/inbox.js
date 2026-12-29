import {connectControls} from "./agent.js";

const mounts = new WeakMap();
const defaults = new WeakMap();
let sequence = 0;
function defaultId(host) {
  if (!defaults.has(host)) defaults.set(host, "inbox-" + ++sequence);
  return defaults.get(host);
}
const icons = {
  comment:"M21 5v11a2 2 0 0 1-2 2H9l-6 4V5a2 2 0 0 1 2-2h14a2 2 0 0 1 2 2ZM8 9h8M8 13h5",
  review:"M21 12a9 9 0 1 1-9-9 9 9 0 0 1 9 9ZM8 12l3 3 5-6",
  update:"M12 3v12m-5-5 5 5 5-5M4 16v4h16v-4"
};
const slug = value => typeof value === "string" && /^[a-z][a-z0-9-]{0,47}$/.test(value);

function node(parent, tag, text) {
  const element = document.createElement(tag);
  if (text !== undefined) element.textContent = text;
  parent.append(element);
  return element;
}

function icon(parent, kind) {
  const wrap = node(parent, "span");
  wrap.className = "gk-inbox-icon";
  wrap.setAttribute("aria-hidden", "true");
  const ns = "http://www.w3.org/2000/svg";
  const svg = document.createElementNS(ns, "svg");
  const path = document.createElementNS(ns, "path");
  svg.setAttribute("viewBox", "0 0 24 24");
  path.setAttribute("d", icons[kind]);
  svg.append(path);
  wrap.append(svg);
}

/** A local snapshot. Use distinct public IDs for simultaneous mounts. */
export function mountInbox(host, {id = defaultId(host), items = [], pageSize = 5} = {}) {
  if (!slug(id) || !Array.isArray(items)) throw new TypeError("Invalid inbox");
  if (!Number.isSafeInteger(pageSize) || pageSize < 1) throw new RangeError("Invalid page size");
  const unread = new Set();
  const records = new Map();
  for (const {key, title, detail = "", time = "", read = false, kind = "comment"} of items) {
    if (!slug(key) || records.has(key) || typeof title !== "string" || !title.trim() ||
        typeof detail !== "string" || typeof time !== "string" || typeof read !== "boolean" ||
        typeof kind !== "string" || !Object.hasOwn(icons, kind))
      throw new TypeError("Invalid notification or duplicate key");
    records.set(key, {title, detail, time, kind});
    if (!read) unread.add(key);
  }
  const keys = [...records.keys()];
  let visible = keys, filter = "all", offset = 0;
  mounts.get(host)?.destroy();
  const root = node(host, "section");
  root.className = "gk-inbox";
  root.dataset.gpuiScope = root.dataset.gpuiId = id;
  root.dataset.gpuiComponent = "inbox";
  root.setAttribute("aria-label", "Notifications");
  function button(parent, action, text, key) {
    const el = node(parent, "button", text);
    el.type = "button";
    el.dataset.gpuiId = id + ":" + action + (key ? ":" + key : "");
    el.dataset.gpuiAction = action;
    return el;
  }
  const header = node(root, "header");
  const count = node(node(header, "h2", "Notifications "), "span");
  count.setAttribute("role", "status");
  const mark = button(header, "mark-all", "Mark all read");
  const filters = node(root, "div");
  filters.className = "gk-inbox-filters";
  const all = button(filters, "all", "All");
  const only = button(filters, "unread", "Unread");
  const list = node(root, "ul");
  const empty = node(root, "p");
  empty.className = "gk-inbox-empty";
  const nav = node(root, "div");
  nav.className = "gk-inbox-pages";
  const prev = button(nav, "prev", "Previous");
  const pageLabel = node(nav, "span");
  pageLabel.setAttribute("role", "status");
  const next = button(nav, "next", "Next");
  const binding = connectControls(root);
  const lifetime = new AbortController();
  const buttons = new Map();

  function paint(el) {
    const read = !unread.has(el.dataset.item);
    el.setAttribute("aria-pressed", String(read));
    el.title = read ? "Mark unread" : "Mark read";
  }

  function publish() {
    const pages = Math.ceil(visible.length / pageSize);
    const page = pages ? offset / pageSize + 1 : 0;
    root.dataset.gpuiState = JSON.stringify({filter, total:keys.length, unread:unread.size, page, pages});
    count.textContent = unread.size + " unread";
    mark.disabled = !unread.size;
    return {page, pages};
  }

  function render() {
    if (offset >= visible.length) offset = Math.max(0, Math.ceil(visible.length / pageSize) - 1) * pageSize;
    const {page, pages} = publish();
    buttons.clear();
    all.setAttribute("aria-pressed", String(filter === "all"));
    only.setAttribute("aria-pressed", String(filter === "unread"));
    empty.hidden = !!pages;
    empty.textContent = filter === "all" ? "No notifications yet." : "You’re all caught up.";
    nav.hidden = pages <= 1;
    pageLabel.textContent = page + " / " + pages;
    prev.disabled = page <= 1;
    next.disabled = page >= pages;
    const fragment = document.createDocumentFragment();
    for (const key of visible.slice(offset, offset + pageSize)) {
      const {title, detail, time, kind} = records.get(key);
      const row = node(fragment, "li");
      row.dataset.kind = kind;
      const item = button(row, "toggle", undefined, key);
      item.dataset.item = key;
      buttons.set(key, item);
      icon(item, kind);
      const copy = node(item, "span");
      copy.className = "gk-inbox-copy";
      node(copy, "strong", title);
      if (detail) node(copy, "span", detail);
      node(item, "small", time);
      node(item, "i").setAttribute("aria-hidden", "true");
      paint(item);
    }
    list.replaceChildren(fragment);
    binding.refresh();
  }

  root.addEventListener("click", event => {
    const el = event.target.closest("button");
    if (!el || !root.contains(el) || !root.isConnected || el.matches(":disabled") ||
        el.closest("[hidden],[inert],[aria-hidden=true],[aria-disabled=true]")) return;
    let slot = -1;
    if (el === all || el === only) {
      const target = el === all ? "all" : "unread";
      if (target === filter && !offset) return;
      filter = target;
      visible = filter === "all" ? keys : keys.filter(key => unread.has(key));
      offset = 0;
    } else if (el === next || el === prev) {
      offset += el === next ? pageSize : -pageSize;
    } else if (el === mark) {
      unread.clear();
      if (filter === "unread") visible = [];
    } else {
      const key = el.dataset.item;
      if (buttons.get(key) !== el) return;
      slot = Array.prototype.indexOf.call(list.children, el.parentElement);
      if (slot < 0 || visible[offset + slot] !== key) return;
      if (!unread.delete(key)) unread.add(key);
      if (filter === "unread") visible.splice(offset + slot, 1);
      else {
        // Preserve the toggled control and its focus on the All page.
        paint(el);
        publish();
        binding.refreshSubtree(el);
        binding.refreshSubtree(mark);
        return;
      }
    }
    render();
    if (slot >= 0) (list.children[Math.min(slot, list.children.length - 1)]?.firstElementChild || only).focus();
    else if (el === mark) (filter === "all" ? all : only).focus();
    else if (el.disabled) (el === next ? prev : next).focus();
  }, {signal:lifetime.signal});
  render();
  const instance = {root, destroy() {
    if (mounts.get(host) !== instance) return;
    mounts.delete(host);
    lifetime.abort();
    binding.destroy();
    records.clear();
    buttons.clear();
    unread.clear();
    visible = [];
    keys.length = 0;
    root.remove();
  }};
  mounts.set(host, instance);
  return instance;
}
