import {connectControls, publishFieldError, inspectFormControl} from "./agent.js?v=85807da924480b2636bd35b7";
import {createButton} from "./shell.js?v=c52346cb1c82f4ff8f0b4bc6";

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
    rows.set(row, {key, address, access, email, role, remove, error});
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

  const required = "Enter an email address.";
  const malformed = "Enter a valid email address.";
  const duplicate = "This address is already listed.";
  let validation;
  function readAddress(email) {
    const address = email.value.trim().toLowerCase();
    if (!address) return {message:required};
    if (email.validity.typeMismatch) return {message:malformed};
    return {address, message:""};
  }
  function errorCode(message) {
    return message === required ? "required" : message === malformed ? "malformed" :
      message === duplicate ? "duplicate" : "";
  }
  function showError({email, error}, message) {
    publishFieldError(email, errorCode(message));
    if (error.textContent === message) return;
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

  // Preview and structural edits always read the entire form. Only an invalid
  // draft keeps a private duplicate index, scoped to this exact row order.
  function validate(focus, mismatch, current) {
    const entries = new Map(), groups = new Map();
    let first, errors = 0;
    for (const row of rows.values()) {
      const order = entries.size;
      // A retry already checked every address up to the mismatch. A later
      // row cannot change an earlier error, but can duplicate an earlier key.
      const reuse = mismatch && order < mismatch.order;
      let entry;
      if (reuse) entry = validation.entries.get(row.email);
      else {
        const value = order === mismatch?.order ? current : readAddress(row.email);
        entry = {row, address:value.address, order, message:value.message};
      }
      entries.set(row.email, entry);
      if (entry.address) {
        const group = groups.get(entry.address);
        if (group) {
          group.push(entry);
          entry.message = duplicate;
        } else groups.set(entry.address, [entry]);
      }
      if (entry.message) {
        first ??= row.email;
        ++errors;
      }
      if (!reuse) showError(row, entry.message);
    }
    validation = errors ? {entries, groups, errors} : undefined;
    publish(first ? "invalid" : focus ? "preview" : "editing");
    if (focus) first?.focus();
  }

  function errors() {
    const result = [];
    if (!validation || signal.aborted) return result;
    for (const {row, message} of validation.entries.values()) {
      if (!message) continue;
      const id = row.key + "-email";
      if (!inspect(id)?.invalid) continue;
      result.push({id, code:errorCode(message)});
    }
    return result;
  }

  function mark(entry, message) {
    if (entry.message === message) return;
    validation.errors += Number(!!message) - Number(!!entry.message);
    entry.message = message;
    showError(entry.row, message);
  }
  function recheck(entry) {
    const {groups} = validation;
    const {address, message} = readAddress(entry.row.email);
    if (address === entry.address) {
      if (!address) mark(entry, message);
      return;
    }
    // Only the two group leaders and the edited field can change status.
    if (entry.address) {
      const previous = groups.get(entry.address);
      const index = previous.indexOf(entry);
      previous.splice(index, 1);
      if (!previous.length) groups.delete(entry.address);
      else if (!index) mark(previous[0], "");
    }
    entry.address = address;
    const group = groups.get(address);
    if (group) {
      let i = group.length;
      while (i && group[i-1].order > entry.order) --i;
      if (!i) mark(group[0], duplicate);
      group.splice(i, 0, entry);
      mark(entry, i ? duplicate : "");
    } else {
      if (address) groups.set(address, [entry]);
      mark(entry, message);
    }
    if (!validation.errors) {
      validation = undefined;
      publish("editing");
    }
  }

  function changed(event) {
    if (phase !== "invalid") return publish("editing");
    // A role selection cannot change address validity or duplicate order.
    if (event?.target.localName === "select") return;
    const entry = validation?.entries.get(event?.target);
    if (entry) recheck(entry);
    else validate(false);
  }
  const blocked = "[hidden],[inert],[aria-disabled=true],[aria-hidden=true]";
  function unavailable(el) {
    return el.hasAttribute("hidden") || el.hasAttribute("inert") ||
      el.getAttribute("aria-disabled") === "true" || el.getAttribute("aria-hidden") === "true";
  }
  function live(control) {
    return root.isConnected && root.contains(control) && !control.matches(":disabled")
      && !control.closest(blocked);
  }
  function clearRows() {
    validation = undefined;
    for (const {email} of rows.values()) {
      email.value = "";
      publishFieldError(email, "");
    }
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
    publishFieldError(record.email, "");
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
    if (!live(preview) || preview.form !== root || preview.parentNode !== footer
        || footer.parentNode !== root || list.parentNode !== root
        || list.childElementCount !== rows.size) return;
    // The button and list share form ancestors. Verify the exact path
    // below the form so unrelated hidden helpers cannot block preview.
    if (unavailable(list)) return;
    let expected = list.firstElementChild;
    for (const [row, {address, access, email, role}] of rows) {
      if (row !== expected || address.parentNode !== row || access.parentNode !== row
          || email.parentNode !== address || role.parentNode !== access
          || email.form !== root || role.form !== root || email.disabled || role.disabled
          || unavailable(row) || unavailable(address) || unavailable(access)
          || unavailable(email) || unavailable(role)) return;
      const value = role.value;
      if (value !== "viewer" && value !== "editor") return;
      expected = row.nextElementSibling;
    }
    // Check all guards before touching any address. A silent host assignment
    // may change duplicate ownership even if the field did not emit input.
    if (validation) {
      let first;
      for (const entry of validation.entries.values()) {
        const current = readAddress(entry.row.email);
        if (current.address !== entry.address ||
            (!current.address && current.message !== entry.message)) return validate(true, entry, current);
        if (entry.message) first ??= entry.row.email;
      }
      first.focus();
      return;
    }
    validate(true);
  }, {signal});
  return {root, inspect, errors, destroy() {
    lifetime.abort();
    binding.destroy();
    clearRows();
    root.remove();
  }};
}
