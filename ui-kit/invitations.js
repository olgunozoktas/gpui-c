import {connectControls, inspectFormControl} from "./agent.js";
import {createButton} from "./shell.js";

let instance = 0;

function part(parent, tag, key, text = "") {
  const node = document.createElement(tag);
  node.dataset.gpuiPart = key;
  node.textContent = text;
  parent.append(node);
  return node;
}

/** Local validation and preview only. No recipient delivery or persistence. */
export function mountInvitations(host) {
  const id = "invitations-" + ++instance;
  const root = part(host, "form", "root");
  root.className = "gk-invitations";
  root.dataset.gpuiId = id;
  root.dataset.gpuiScope = root.dataset.gpuiComponent = "invitations";
  root.setAttribute("aria-label", "Invite teammates");
  root.noValidate = true;
  root.autocomplete = "off";
  const lifetime = new AbortController();
  const {signal} = lifetime;
  const rows = new Map();
  let sequence = 0;
  let phase = "editing";
  let publishedCount = 0;
  const intro = part(root, "div", "intro");
  part(intro, "strong", "title", "Add teammates");
  part(intro, "span", "hint", "Preview only. No invitations will be sent.");
  const list = part(root, "div", "list");
  const bar = part(root, "div", "bar");
  const footer = part(root, "div", "footer");
  const status = part(footer, "span", "status");
  status.setAttribute("role", "status");

  function button(parent, key, label, variant, type = "button") {
    const control = createButton({label, variant, type, action:key});
    control.dataset.gpuiPart = key;
    control.dataset.gpuiId = id + "-" + key;
    parent.append(control);
    return control;
  }
  const add = button(bar, "add", "+ Add another", "quiet");
  const reset = button(footer, "reset", "Reset", "secondary", "reset");
  const preview = button(footer, "preview", "Preview", "primary", "submit");

  const fixed = new Map([add, reset, preview].map(el =>
    [el.dataset.gpuiId, {el, parent:el.parentNode, action:el.dataset.gpuiAction}]));
  const recipients = new Map();
  function inspect(controlId, options) {
    if (signal.aborted || root.parentNode !== host || root.dataset.gpuiId !== id) return null;
    const slot = fixed.get(controlId) || recipients.get(controlId);
    if (!slot) return null;
    if (slot.row) {
      if (list.parentNode !== root || slot.row.parentNode !== list || slot.row.dataset.gpuiId !== slot.key
          || (slot.parent !== slot.row && slot.parent.parentNode !== slot.row)) return null;
    } else if (slot.parent.parentNode !== root) return null;
    return inspectFormControl(root, slot, controlId, phase, options);
  }

  function appendRow() {
    const key = id + "-row-" + ++sequence;
    // Publish a complete row so the observer visits its subtree only once.
    const row = document.createElement("div");
    row.dataset.gpuiPart = "row";
    row.dataset.gpuiId = key;
    row.setAttribute("role", "group");
    const address = part(row, "div", "address");
    const caption = part(address, "label", "label", "Email address");
    const email = part(address, "input", "email");
    email.type = "email";
    email.required = true;
    email.spellcheck = false;
    email.placeholder = "name@example.invalid";
    caption.htmlFor = email.id = email.dataset.gpuiId = key + "-email";
    const error = part(address, "span", "error");
    error.id = key + "-error";
    error.hidden = true;
    const access = part(row, "div", "access");
    const label = part(access, "label", "label", "Role");
    const role = part(access, "select", "role");
    label.htmlFor = role.id = role.dataset.gpuiId = key + "-role";
    role.add(new Option("Viewer", "viewer"));
    role.add(new Option("Editor", "editor"));
    const remove = button(row, "remove", "×", "secondary");
    remove.dataset.gpuiId = key + "-remove";
    rows.set(row, {key, email, role, remove, error});
    for (const el of [email, role, remove]) {
      recipients.set(el.dataset.gpuiId, {el, parent:el.parentNode, row, key, action:el === remove ? "remove" : "set"});
    }
    row.setAttribute("aria-label", "Recipient " + rows.size);
    remove.setAttribute("aria-label", "Remove recipient " + rows.size);
    remove.disabled = rows.size === 1;
    list.append(row);
    if (rows.size === 2) rows.get(list.firstElementChild).remove.disabled = false;
    return email;
  }

  function renumberAfterRemoval(first) {
    // Count back from the new size. Earlier labels and stable IDs stay untouched.
    let index = rows.size;
    for (let row = list.lastElementChild; row; row = row.previousElementSibling) {
      const record = rows.get(row);
      if (!record) continue;
      row.setAttribute("aria-label", "Recipient " + index);
      record.remove.setAttribute("aria-label", "Remove recipient " + index);
      if (row === first) break;
      --index;
    }
  }

  function publish(next) {
    const count = rows.size;
    if (next === phase && publishedCount === count) return;
    publishedCount = count;
    phase = next;
    root.dataset.gpuiState = JSON.stringify({phase, count});
    status.textContent = phase === "preview" ? count + (count === 1 ? " recipient" : " recipients") + " · Preview only"
      : phase === "invalid" ? "Check the highlighted addresses." : "";
  }

  function validate(focus) {
    const seen = new Set();
    let first;
    for (const {email, error} of rows.values()) {
      const address = email.value.trim().toLowerCase();
      const message = !address ? "Enter an email address."
        : email.validity.typeMismatch ? "Enter a valid email address."
        : seen.has(address) ? "This address is already listed." : "";
      if (!message) seen.add(address);
      if (message && !first) first = email;
      if (error.textContent === message) continue;
      error.textContent = message;
      error.hidden = !message;
      if (message) {
        email.setAttribute("aria-invalid", "true");
        email.setAttribute("aria-describedby", error.id);
      } else {
        email.removeAttribute("aria-invalid");
        email.removeAttribute("aria-describedby");
      }
      // Focus handlers run before the observer publishes changed ARIA state.
      binding.refreshSubtree(email);
    }
    publish(first ? "invalid" : focus ? "preview" : "editing");
    if (focus) first?.focus();
  }

  function changed(event) {
    // A role selection cannot change address validity or duplicate order.
    if (phase === "invalid" && event?.target.localName === "select") return;
    if (phase === "invalid") validate(false);
    else publish("editing");
  }
  function live(control) {
    return root.isConnected && root.contains(control) && !control.matches(":disabled")
      && !control.closest("[hidden],[inert],[aria-disabled=true],[aria-hidden=true]");
  }
  function clearRows() {
    for (const {email} of rows.values()) email.value = "";
    rows.clear();
    recipients.clear();
  }
  function start() {
    clearRows();
    list.replaceChildren();
    const first = appendRow();
    publish("editing");
    return first;
  }
  start();
  const binding = connectControls(root);
  add.addEventListener("click", () => {
    if (!live(add) || list.childElementCount !== rows.size) return;
    const email = appendRow();
    changed();
    binding.refreshSubtree(list.lastElementChild);
    if (rows.size === 2) binding.refreshSubtree(rows.get(list.firstElementChild).remove);
    email.focus();
  }, {signal});
  list.addEventListener("click", event => {
    const row = event.target.closest('[data-gpui-part="row"]');
    const record = rows.get(row);
    if (!record || event.target !== record.remove || !live(record.remove)
        || rows.size === 1 || list.childElementCount !== rows.size) return;
    const next = row.nextElementSibling;
    const target = rows.get(next || row.previousElementSibling);
    if (!target || row.parentNode !== list || !live(target.email)) return;
    record.email.value = "";
    for (const part of ["email", "role", "remove"]) recipients.delete(record.key + "-" + part);
    rows.delete(row);
    row.remove();
    if (next) renumberAfterRemoval(next);
    if (rows.size === 1) target.remove.disabled = true;
    changed();
    if (rows.size === 1) binding.refreshSubtree(target.remove);
    target.email.focus();
  }, {signal});
  for (const name of ["input", "change"]) list.addEventListener(name, changed, {signal});
  root.addEventListener("reset", event => {
    event.preventDefault();
    if (!live(reset)) return;
    const email = start();
    binding.refreshSubtree(list);
    email.focus();
  }, {signal});
  root.addEventListener("submit", event => {
    event.preventDefault();
    if (!live(preview)) return;
    for (const [row, {email, role}] of rows) {
      if (row.parentNode !== list || !live(email) || !live(role)
          || !["viewer", "editor"].includes(role.value)) return;
    }
    validate(true);
  }, {signal});
  return {root, inspect, destroy() {
    lifetime.abort();
    binding.destroy();
    clearRows();
    root.remove();
  }};
}
