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

function validatePage(result, filter, requested, pageSize) {
  const {total, unread, items} = result;
  if (!Number.isSafeInteger(total) || !Number.isSafeInteger(unread) ||
      unread < 0 || total < unread || !Array.isArray(items)) throw new TypeError("Invalid totals");
  const length = filter === "all" ? total : unread;
  const page = Math.min(requested, Math.ceil(length / pageSize));
  const offset = Math.max(0, page - 1) * pageSize;
  if (items.length !== Math.min(pageSize, length - offset)) throw new RangeError("Invalid page length");
  const data = snapshot(items);
  if (filter === "unread" ? data.initialCount !== items.length :
      data.initialCount > unread || items.length - data.initialCount > total - unread)
    throw new RangeError("Inconsistent read flags");
  return {...data, total, unread, offset};
}

/** Choose a local snapshot or a host that supplies one page per request. */
export function mountInbox(host, {id = defaultId(host), items, pageSize = 5, source, deferOffscreen = false} = {}) {
  if (typeof deferOffscreen !== "boolean") throw new TypeError("Expected a boolean deferOffscreen");
  if (!slug(id) || (items !== undefined && !Array.isArray(items)) ||
      (source !== undefined && (typeof source !== "function" || items !== undefined)))
    throw new TypeError("Expected local items or a page source");
  if (!Number.isSafeInteger(pageSize) || pageSize < 1) throw new RangeError("Invalid page size");
  let {records, flags, initialCount:unread} = snapshot(items ?? []);
  let total = records.length;
  let filter = "all", offset = 0;
  // Only the current unread page can lose rows. Earlier pages therefore
  // keep their source boundaries until the next filter change.
  const starts = [0];
  const shown = [];
  const previousMount = mounts.get(host);
  const root = node(host, "section");
  root.className = "gk-inbox";
  root.dataset.gpuiScope = root.dataset.gpuiId = id;
  root.dataset.gpuiComponent = "inbox";
  if (deferOffscreen) root.dataset.gpuiLayout = "deferred";
  root.setAttribute("aria-label", "Notifications");
  const controls = new Map();
  const rowPrefix = id + ":toggle:";
  function button(parent, action, text, key) {
    const el = node(parent, "button", text);
    el.type = "button";
    el.dataset.gpuiId = id + ":" + action + (key ? ":" + key : "");
    el.dataset.gpuiAction = action;
    if (!key) controls.set(el.dataset.gpuiId, {el, action, parent});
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
  const retry = source && button(root, "retry", "Retry");
  if (source) {
    empty.tabIndex = -1;
    empty.setAttribute("role", "status");
    empty.dataset.gpuiScope = id + ":status";
    retry.hidden = true;
  }
  const binding = connectControls(root);
  const lifetime = new AbortController();
  const buttons = new Map();

  function paint(el, index) {
    const read = !flags[index];
    el.setAttribute("aria-pressed", String(read));
    el.title = read ? "Mark unread" : "Mark read";
  }

  let phase = "ready", pending, requested = 1;

  function publish() {
    const pages = Math.ceil((filter === "all" ? total : unread) / pageSize);
    const page = pages ? offset / pageSize + 1 : 0;
    root.dataset.gpuiState = JSON.stringify({filter, total, unread, page, pages, phase:source ? phase : undefined});
    count.textContent = unread + " unread";
    mark.disabled = !unread;
    return {page, pages};
  }

  function render() {
    shown.length = 0;
    if (source) {
      for (let i = 0; i < records.length; i++) shown.push(i);
      root.setAttribute("aria-busy", "false");
      all.disabled = only.disabled = false;
      retry.hidden = true;
    } else if (filter === "unread") {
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
      buttons.set(key, {item, row, slot:buttons.size});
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

  function showStatus(message) {
    const busy = phase !== "error";
    root.setAttribute("aria-busy", String(busy));
    root.dataset.gpuiState = JSON.stringify({filter, phase, requested, total:null, unread:null, page:0, pages:0});
    count.textContent = "";
    all.setAttribute("aria-pressed", String(filter === "all"));
    only.setAttribute("aria-pressed", String(filter === "unread"));
    all.disabled = only.disabled = phase === "saving";
    mark.disabled = prev.disabled = next.disabled = true;
    nav.hidden = true;
    retry.hidden = busy;
    empty.textContent = message;
    empty.hidden = false;
    buttons.clear();
    list.replaceChildren();
    binding.refresh();
  }

  async function load(target, page, change = null, trigger = null, slot = -1) {
    if (lifetime.signal.aborted || phase === "saving") return;
    const previous = pending;
    const request = new AbortController();
    pending = request;
    const current = () => pending === request && !lifetime.signal.aborted;
    const tree = root.getRootNode();
    const hold = trigger && tree.activeElement === trigger && trigger !== all && trigger !== only;
    filter = target;
    requested = page;
    phase = change ? "saving" : "loading";
    records = [];
    flags = null;
    showStatus(change ? "Updating notifications…" : "Loading notifications…");
    previous?.abort();
    if (!current()) return;
    if (hold && (!tree.activeElement || tree.activeElement === trigger || tree.activeElement === document.body)) empty.focus({preventScroll:true});
    if (!current()) return;
    let data;
    try {
      const result = await source({filter, page, pageSize, signal:request.signal, change});
      if (!current()) return;
      data = validatePage(result, target, page, pageSize);
    } catch {
      if (!current()) return;
      pending = null;
      phase = "error";
      showStatus(change ? "Update not confirmed. Retry to refresh." : "Could not load notifications.");
      if (tree.activeElement === empty) retry.focus();
      return;
    }
    if (!current()) return;
    pending = null;
    phase = "ready";
    ({records, flags, total, unread, offset} = data);
    requested = offset / pageSize + 1;
    const restore = tree.activeElement === empty;
    render();
    if (!restore || lifetime.signal.aborted || pending) return;
    const item = list.children[Math.min(slot, list.children.length - 1)]?.firstElementChild;
    const pager = trigger === prev || trigger === next;
    const fallback = filter === "all" ? all : only;
    (item || (pager && !nav.hidden ? (trigger.disabled ? (trigger === next ? prev : next) : trigger) : fallback)).focus();
  }

  function currentRow(key) {
    const entry = buttons.get(key);
    if (!entry || entry.item.parentNode !== entry.row || list.children[entry.slot] !== entry.row ||
        records[shown[entry.slot]]?.key !== key || entry.item.dataset.item !== key) return null;
    return entry;
  }

  function sourceClick(el) {
    if (el === retry) return load(filter, requested, null, el);
    if (el === all || el === only) return load(el === all ? "all" : "unread", 1);
    if (phase !== "ready") return;
    if (el === next || el === prev) return load(filter, requested + (el === next ? 1 : -1), null, el);
    if (el === mark) return load(filter, requested, {key:null, read:true}, el);
    const key = el.dataset.item;
    const entry = currentRow(key);
    if (entry?.item === el)
      return load(filter, requested, {key, read:!!flags[entry.slot]}, el, entry.slot);
  }

  // Follow the focused modal through open shadow roots. closest() alone
  // stops at the first shadow boundary, even when its host is inert.
  // The live collection lets repeated lookups reuse the browser's dialog
  // index when focus has fallen back to body (including a blurred modal).
  function availability(el) {
    const doc = el.ownerDocument;
    let active = doc.activeElement;
    while (active?.shadowRoot?.activeElement) active = active.shadowRoot.activeElement;
    let modal = active?.closest("dialog:modal");
    if (!active || active === doc.body) {
      const dialogs = doc.getElementsByTagName("dialog");
      for (let i = 0; i < dialogs.length; i++) {
        if (dialogs[i].matches(":modal")) {
          modal = dialogs[i];
          break;
        }
      }
    }
    let inside = !modal;
    let disabled = el.matches(":disabled");
    for (let node = el; node; node = node.getRootNode().host) {
      if (node.closest("[hidden],[inert],[aria-hidden=true]")) return null;
      if (node.closest("[aria-disabled=true]")) disabled = true;
      if (modal && modal.contains(node)) inside = true;
    }
    return inside ? {disabled} : null;
  }

  root.addEventListener("click", event => {
    const el = event.target.closest("button");
    if (!el || !root.contains(el) || !root.isConnected || availability(el)?.disabled !== false) return;
    if (source) return sourceClick(el);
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
      const entry = currentRow(key);
      if (entry?.item !== el) return;
      slot = entry.slot;
      const index = shown[slot];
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
  // Reuse the live page index. Do not resolve arbitrary selectors, retain
  // detached rows or measure layout when only semantic state is requested.
  function inspect(controlId, {bounds = false, colors = false} = {}) {
    if (typeof controlId !== "string" || lifetime.signal.aborted ||
        mounts.get(host) !== instance || root.parentNode !== host || !root.isConnected) return null;
    let el, action;
    if (controlId.startsWith(rowPrefix)) {
      const key = controlId.slice(rowPrefix.length);
      el = currentRow(key)?.item;
      if (!el) return null;
      action = "toggle";
    } else {
      const fixed = controls.get(controlId);
      if (!fixed || fixed.el.parentNode !== fixed.parent) return null;
      ({el, action} = fixed);
    }
    if (!root.contains(el) || el.dataset.gpuiId !== controlId || el.dataset.gpuiAction !== action) return null;
    const state = availability(el);
    if (!state) return null;
    const result = {id:controlId, action, disabled:state.disabled, focused:el.getRootNode().activeElement === el};
    const pressed = el.getAttribute("aria-pressed");
    if (pressed !== null) result.pressed = pressed === "true";
    if (bounds === true) {
      const {x, y, width, height} = el.getBoundingClientRect();
      result.bounds = {x, y, width, height};
    }
    if (colors === true) {
      const {color, backgroundColor} = getComputedStyle(el);
      result.colors = {color, backgroundColor};
    }
    return result;
  }

  const instance = {root, inspect, destroy() {
    if (lifetime.signal.aborted) return;
    if (mounts.get(host) === instance) mounts.delete(host);
    lifetime.abort();
    binding.destroy();
    records.length = shown.length = starts.length = 0;
    buttons.clear();
    flags = null;
    root.remove();
    pending?.abort();
    pending = null;
  }};
  if (source) instance.reload = () => {
    const active = root.getRootNode().activeElement;
    const trigger = root.contains(active) ? active : null;
    const slot = trigger ? Array.prototype.indexOf.call(list.children, trigger.parentElement) : -1;
    return load(filter, requested, null, trigger, slot);
  };
  // Publish ownership first. Aborting the old request can synchronously remount.
  mounts.set(host, instance);
  previousMount?.destroy();
  if (mounts.get(host) === instance) {
    if (source) instance.reload();
    else render();
  }
  return instance;
}
