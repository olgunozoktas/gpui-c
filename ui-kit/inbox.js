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

function snapshot(items) {
  const keys = new Set();
  const records = new Array(items.length);
  const flags = new Uint8Array(items.length);
  let initialCount = 0;
  for (let index = 0; index < flags.length; ++index) {
    const {key, title, detail = "", time = "", read = false, kind = "comment"} = items[index];
    if (!slug(key) || typeof title !== "string" || !title.trim() ||
        typeof detail !== "string" || typeof time !== "string" || typeof read !== "boolean" ||
        typeof kind !== "string" || !Object.hasOwn(icons, kind))
      throw new TypeError("Invalid notification");
    if (keys.add(key).size !== index + 1) throw new TypeError("Duplicate notification key");
    if (!read) {
      flags[index] = 1;
      initialCount++;
    }
    records[index] = {key, title, detail, time, kind};
  }
  return {records, flags, initialCount};
}

/** A local snapshot. Use distinct public IDs for simultaneous mounts. */
export function mountInbox(host, {id = defaultId(host), items = [], pageSize = 5} = {}) {
  if (!slug(id) || !Array.isArray(items)) throw new TypeError("Invalid inbox");
  if (!Number.isSafeInteger(pageSize) || pageSize < 1) throw new RangeError("Invalid page size");
  let {records, flags, initialCount:unread} = snapshot(items);
  let filter = "all", offset = 0;
  // Only the current unread page can lose rows. Earlier pages therefore
  // keep their source boundaries until the next filter change.
  const starts = [0];
  const shown = [];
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

  function paint(el, index) {
    const read = !flags[index];
    el.setAttribute("aria-pressed", String(read));
    el.title = read ? "Mark unread" : "Mark read";
  }

  function publish() {
    const pages = Math.ceil((filter === "all" ? records.length : unread) / pageSize);
    const page = pages ? offset / pageSize + 1 : 0;
    root.dataset.gpuiState = JSON.stringify({filter, total:records.length, unread, page, pages});
    count.textContent = unread + " unread";
    mark.disabled = !unread;
    return {page, pages};
  }

  function render() {
    shown.length = 0;
    if (filter === "unread") {
      if (offset && offset >= unread) {
        starts.pop();
        offset -= pageSize;
      }
      let cursor = starts[starts.length - 1];
      const end = Math.min(pageSize, unread - offset);
      while (shown.length < end) {
        const index = flags.indexOf(1, cursor);
        if (index < 0) throw new Error("Inconsistent unread count");
        shown.push(index);
        cursor = index + 1;
      }
    } else {
      const end = Math.min(records.length, offset + pageSize);
      for (let i = offset; i < end; ++i) shown.push(i);
    }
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
    for (const index of shown) {
      const {key, title, detail, time, kind} = records[index];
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
      paint(item, index);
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
      starts.length = 1;
      starts[0] = 0;
      offset = 0;
    } else if (el === next || el === prev) {
      if (filter === "unread") {
        if (el === next) starts.push(shown[shown.length - 1] + 1);
        else starts.pop();
      }
      offset += el === next ? pageSize : -pageSize;
    } else if (el === mark) {
      flags.fill(0);
      unread = 0;
      starts.length = 1;
      starts[0] = 0;
      if (filter === "unread") offset = 0;
    } else {
      const key = el.dataset.item;
      if (buttons.get(key) !== el) return;
      slot = Array.prototype.indexOf.call(list.children, el.parentElement);
      const index = shown[slot];
      if (index === undefined || records[index].key !== key) return;
      flags[index] ^= 1;
      unread += flags[index] ? 1 : -1;
      // Do not scan the growing read prefix again when draining a page.
      if (filter === "unread" && slot === 0) starts[starts.length - 1] = index + 1;
      if (filter === "all") {
        // Preserve the toggled control and its focus on the All page.
        paint(el, index);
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
    records.length = shown.length = starts.length = 0;
    buttons.clear();
    flags = null;
    root.remove();
  }};
  mounts.set(host, instance);
  return instance;
}
