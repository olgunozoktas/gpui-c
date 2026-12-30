import { connectControls, controlAvailability, inspectControl } from "./agent.js?v=2367bc1a735351dd53714a41";

let serial = 0;
const dayMs = 86400000;
const iso = date => date.toISOString().slice(0, 10);
const utc = date => new Date(date + "T00:00:00Z");
const shift = (date, n) => iso(new Date(+utc(date) + n * dayMs));
const length = month => {
  const date = utc(month + "-01");
  date.setUTCMonth(date.getUTCMonth() + 1, 0);
  return date.getUTCDate();
};
const months = new Intl.DateTimeFormat("en", {month:"long", year:"numeric", timeZone:"UTC"});
const dates = new Intl.DateTimeFormat("en-GB", {day:"numeric", month:"short", year:"numeric", timeZone:"UTC"});

export function mountDateRangePicker(host, {month = iso(new Date()).slice(0,7), value, onChange} = {}) {
  if (typeof month !== "string" || !/^[1-9]\d{3}-(0[1-9]|1[0-2])$/.test(month))
    throw new RangeError("Expected YYYY-MM in years 1000–9999");
  const valid = d => typeof d === "string" && /^[1-9]\d{3}-\d{2}-\d{2}$/.test(d) &&
    Number.isFinite(+utc(d)) && iso(utc(d)) === d;
  if (value != null && (!valid(value.start) || !valid(value.end) || value.start > value.end))
    throw new RangeError("Expected ordered ISO dates");
  const id = "period-" + ++serial;
  const events = new AbortController();
  const listen = (el, type, fn) => el.addEventListener(type, fn, {signal:events.signal});
  const node = (parent, tag, part, text = "") => {
    const el = document.createElement(tag);
    el.dataset.gpuiPart = part;
    el.textContent = text;
    parent.append(el);
    return el;
  };
  const slots = new Map();
  const button = (parent, part, text) => {
    const el = node(parent, "button", part, text);
    el.type = "button";
    el.dataset.gpuiId = id + "-" + part;
    el.dataset.gpuiAction = part;
    slots.set(el.dataset.gpuiId, {el, part, action:part, parent});
    return el;
  };
  // Clone only static attributes. Never reuse an exposed day or copy host edits.
  const dayButton = document.createElement("button");
  dayButton.type = "button";
  dayButton.dataset.gpuiPart = "day";
  dayButton.dataset.gpuiComponent = "button";
  dayButton.dataset.gpuiAction = "select";
  dayButton.dataset.gpuiActions = '["select"]';
  dayButton.setAttribute("aria-pressed", "false");
  dayButton.tabIndex = -1;
  const root = node(host, "section", "root");
  root.className = "gk-period gk-panel gk-rounded";
  root.dataset.gpuiId = id;
  root.dataset.gpuiComponent = root.dataset.gpuiScope = "date-range-picker";
  root.setAttribute("aria-label", "Date range");
  const summary = node(root, "div", "summary");
  node(summary, "strong", "title", "Date range").className = "gk-title";
  const output = node(summary, "output", "selection");
  output.setAttribute("aria-atomic", "true");
  const shortcuts = node(summary, "div", "shortcuts");
  const week = button(shortcuts, "week", "First 7 days");
  const full = button(shortcuts, "month", "Full month");
  const clear = button(shortcuts, "reset", "Clear");
  const calendar = node(root, "div", "calendar");
  const head = node(calendar, "div", "header");
  const prev = button(head, "previous", "‹");
  prev.setAttribute("aria-label", "Previous month");
  const title = node(head, "strong", "month-title");
  title.setAttribute("aria-live", "polite");
  const next = button(head, "next", "›");
  next.setAttribute("aria-label", "Next month");
  const grid = node(calendar, "div", "days");
  grid.setAttribute("role", "group");
  grid.setAttribute("aria-label", "Choose start and end dates. Use arrow keys to move.");
  const controls = connectControls(root);
  let start = value?.start ?? null, end = value?.end ?? null, cursor = month + "-01", rendered;
  let days = [];
  const phase = () => end ? "complete" : start ? "end" : "start";
  function slotFor(controlId) {
    const slot = slots.get(controlId);
    if (!slot || events.signal.aborted || root.parentNode !== host || root.dataset.gpuiId !== id)
      return null;
    const {el, part, parent, date} = slot;
    if (el.parentNode !== parent || el.dataset.gpuiPart !== part ||
        (date && el.dataset.date !== date)) return null;
    if (parent === shortcuts ? shortcuts.parentNode !== summary || summary.parentNode !== root
        : parent.parentNode !== calendar || calendar.parentNode !== root) return null;
    return slot;
  }
  function inspect(controlId, options) {
    const slot = slotFor(controlId);
    if (!slot) return null;
    const state = inspectControl(root, slot.el, controlId, slot.action, options);
    if (state) state.phase = phase();
    return state;
  }
  function enabled(el) {
    const slot = slotFor(el?.dataset?.gpuiId);
    return !!slot && slot.el === el && el.isConnected && slot.action === el.dataset.gpuiAction &&
      controlAvailability(el)?.disabled === false;
  }
  function draw() {
    if (rendered === month) return;
    // Drop the previous month's identities even if a host edited a button ID.
    for (const [key, slot] of slots) if (slot.date) slots.delete(key);
    rendered = month;
    const first = utc(month + "-01");
    title.textContent = months.format(first);
    prev.disabled = month === "1000-01";
    next.disabled = month === "9999-12";
    const fragment = document.createDocumentFragment();
    for (const label of ["Mo","Tu","We","Th","Fr","Sa","Su"])
      node(fragment, "span", "weekday", label).setAttribute("aria-hidden","true");
    for (let i = (first.getUTCDay()+6)%7; i > 0; --i) node(fragment, "span", "pad");
    const firstMs = +first;
    days = Array.from({length:length(month)}, (_, i) => {
      const date = month + "-" + String(i+1).padStart(2,"0");
      const el = dayButton.cloneNode();
      const key = id + "-" + date;
      el.textContent = i+1;
      el.dataset.gpuiId = key;
      el.dataset.date = date;
      el.setAttribute("aria-label", dates.format(firstMs + i * dayMs));
      fragment.append(el);
      const slot = {el, part:"day", action:"select", parent:grid, date};
      slots.set(key, slot);
      return slot;
    });
    grid.replaceChildren(fragment);
  }
  function paint() {
    draw();
    if (events.signal.aborted) return;
    for (const {el, date:d} of days) {
      const edge = d === start || d === end;
      const pressed = String(edge || !!(end && start < d && d < end));
      if (el.getAttribute("aria-pressed") !== pressed) el.setAttribute("aria-pressed", pressed);
      el.toggleAttribute("data-edge", edge);
      const index = d === cursor ? 0 : -1;
      if (el.getAttribute("tabindex") !== String(index)) el.tabIndex = index;
    }
    clear.disabled = !start;
    root.dataset.gpuiState = JSON.stringify({phase:phase()});
    controls.refresh();
  }
  function update(a, b) {
    if (events.signal.aborted || (a === start && b === end)) return;
    start = a;
    end = b;
    describe();
    paint();
    onChange?.({start,end});
  }
  function describe() {
    output.replaceChildren();
    node(output, "span", "from", start ? dates.format(utc(start)) : "Choose a start date");
    node(output, "span", "to", end ? dates.format(utc(end)) : start ? "Choose an end date" : "Then choose an end date");
    if (end) node(output, "strong", "duration", ((utc(end)-utc(start))/dayMs+1) + (start === end ? " day" : " days"));
  }
  function move(date, focus) {
    if (date.length !== 10 || date < "1000-01-01" || date > "9999-12-31") return;
    const index = Number(date.slice(-2)) - 1;
    if (month !== date.slice(0,7)) {
      const dialog = focus && grid.closest("dialog:modal");
      cursor = date;
      month = date.slice(0,7);
      paint();
      // Replacing a focused month may synchronously invoke host blur handlers.
      if (events.signal.aborted || cursor !== date) return;
      // A focused day was removed. Only the browser may restore focus in the
      // originating modal when the document temporarily has no focused dialog.
      const doc = grid.ownerDocument;
      if (dialog && doc.activeElement === doc.body && dialog.matches(":modal") && dialog.contains(grid)) {
        const el = days[index].el;
        if (slotFor(el.dataset.gpuiId)?.el === el && el.dataset.gpuiAction === "select" &&
            !el.closest("[aria-disabled=true],[aria-hidden=true],[hidden],[inert]")) el.focus();
        return;
      }
    }
    const target = days[index].el;
    if (!enabled(target)) return;
    if (cursor !== date) {
      days[Number(cursor.slice(-2))-1].el.tabIndex = -1;
      target.tabIndex = 0;
      cursor = date;
    }
    if (focus) target.focus();
  }
  function page(delta, focus, source = cursor) {
    if (!enabled(delta < 0 ? prev : next)) return;
    const date = utc(month + "-01");
    date.setUTCMonth(date.getUTCMonth()+delta);
    const target = iso(date).slice(0,7);
    move(target + "-" + String(Math.min(length(target), Number(source.slice(-2)))).padStart(2,"0"), focus);
  }
  listen(prev, "click", () => page(-1,false));
  listen(next, "click", () => page(1,false));
  listen(grid, "keydown", e => {
    if (!e.target.dataset.date || e.altKey || e.ctrlKey || e.metaKey || !enabled(e.target)) return;
    const date = e.target.dataset.date;
    const weekday = (utc(date).getUTCDay()+6)%7;
    const delta = {ArrowLeft:-1, ArrowRight:1, ArrowUp:-7, ArrowDown:7, Home:-weekday, End:6-weekday}[e.key];
    if (typeof delta === "number") move(shift(date,delta),true);
    else if (e.key === "PageUp" || e.key === "PageDown") page(e.key === "PageUp" ? -1 : 1,true,date);
    else return;
    e.preventDefault();
  });
  listen(grid, "click", e => {
    const date = e.target.dataset.date;
    if (!date || !enabled(e.target)) return;
    cursor = date;
    if (!start || end) update(date,null);
    else if (date < start) update(date,start);
    else update(start,date);
  });
  const reset = () => update(null,null);
  listen(clear, "click", () => {
    if (!enabled(clear)) return;
    const focused = root.getRootNode().activeElement === clear;
    reset();
    if (focused && !events.signal.aborted) move(cursor, true);
  });
  listen(week, "click", () => enabled(week) && update(month+"-01",month+"-07"));
  listen(full, "click", () => enabled(full) && update(month+"-01",month+"-"+length(month)));
  describe();
  paint();
  return {root, inspect, get value() { return {start,end}; }, reset,
    destroy() { events.abort(); controls.destroy(); slots.clear(); days = []; root.remove(); }};
}
