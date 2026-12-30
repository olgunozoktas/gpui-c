import {connectControls, publishFieldError, inspectFormControl} from "./agent.js?v=85807da924480b2636bd35b7";
import {mountSplitLayout, createButton} from "./shell.js?v=c52346cb1c82f4ff8f0b4bc6";

let sequence = 0;

function checkMode(mode) {
  if (mode !== "login" && mode !== "forgot-password") throw new RangeError("Unknown account mode");
}

function append(parent, tag, part, text = "") {
  const element = document.createElement(tag);
  element.dataset.gpuiPart = part;
  element.textContent = text;
  parent.append(element);
  return element;
}

// Only explicit application callbacks receive values. The default is a local preview.
export function mountAccount(host, {mode = "login", onSignIn, onRecover} = {}) {
  checkMode(mode);
  const instance = ++sequence;
  const layout = mountSplitLayout(host, {
    title:"Your workspace",
    description:"One place for your projects, files and team."
  });
  const {root, main} = layout;
  const layoutId = root.dataset.gpuiId;
  // The split layout owns this binding across both modes. A second observer
  // on the form would replay every input and attribute change.
  const binding = connectControls(root);
  let view, destroyed = false;

  function render(mode) {
    const login = mode === "login";
    const callback = login ? onSignIn : onRecover;
    const id = mode + "-" + instance;
    const events = new AbortController();
    const options = {signal:events.signal};
    const form = append(main, "form", "root");
    form.className = "gk-account";
    form.dataset.gpuiScope = form.dataset.gpuiComponent = mode;
    form.dataset.gpuiId = id;
    form.noValidate = true;
    if (callback) form.tabIndex = -1;
    form.autocomplete = callback ? "on" : "off";
    // Keep this guard even if an old form is reinserted after teardown.
    form.addEventListener("submit", event => event.preventDefault());

    const header = append(form, "header", "header");
    const title = append(header, "h2", "title", login ? "Sign in" : "Forgot your password?");
    title.id = id + "-title";
    form.setAttribute("aria-labelledby", title.id);
    append(header, "p", "description", callback
      ? (login ? "Enter your account details." : "Enter your email to request a reset link.")
      : "Offline demo. Use sample details only.");

    const slots = new Map();
    function identify(element, part, parent) {
      slots.set(id + "-" + part, {
        el:element, parent, action:element.localName === "input" ? "set" : part,
        group:parent === form ? null : parent.parentNode
      });
      element.dataset.gpuiPart = part;
      element.dataset.gpuiId = id + "-" + part;
      element.dataset.gpuiComponent = mode;
      element.id = "gk-" + element.dataset.gpuiId;
    }
    function button(parent, part, label, action) {
      const submit = part === "submit";
      const element = createButton({label, variant:submit ? "primary" : "quiet",
        type:submit ? "submit" : "button", action:part});
      identify(element, part, parent);
      if (action) element.addEventListener("click", action, options);
      parent.append(element);
      return element;
    }

    let phase, request;
    const fields = [];
    function field(type, text, autocomplete) {
      const group = append(form, "div", "field");
      const label = append(group, "label", "label", text);
      const row = append(group, "div", "entry");
      const input = append(row, "input", type);
      identify(input, type, row);
      input.dataset.gpuiAction = "set";
      input.type = type;
      input.required = true;
      input.autocomplete = callback ? autocomplete : "off";
      input.spellcheck = false;
      label.htmlFor = input.id;
      const error = append(group, "div", "error");
      error.id = input.id + "-error";
      error.setAttribute("role", "alert");
      input.setAttribute("aria-describedby", error.id);
      const record = {id:input.dataset.gpuiId, input, validate, error, showError, code:""};
      function showError() {
        if (record.code && input.getRootNode().activeElement === input) {
          group.scrollIntoView({block:"nearest", inline:"nearest", behavior:"instant"});
        }
      }
      input.addEventListener("focus", showError, options);
      function validate() {
        const validity = input.validity;
        record.code = validity.valueMissing ? "required" : validity.typeMismatch ? "malformed" : "";
        publishFieldError(input, record.code);
        const message = record.code === "required" ? "Enter your " + text.toLowerCase() + "."
          : record.code === "malformed" ? "Enter a valid email address." : "";
        if (error.textContent !== message) error.textContent = message;
        if (input.ariaInvalid !== String(!!message)) input.setAttribute("aria-invalid", String(!!message));
        return !message;
      }
      fields.push(record);
      input.addEventListener("input", () => {
        if (phase === "idle" || phase === "pending" || submit.disabled) return;
        if (phase !== "invalid") {
          update("idle");
          return;
        }
        // A previously corrected field can regress while another remains invalid.
        const previous = record.code;
        validate();
        if (previous === record.code) return;
        if (!record.code && !fields.some(f => f.code)) update("idle");
        else if (!previous || !record.code) binding.refreshSubtree(input);
        showError();
      }, options);
      return input;
    }

    const email = field("email", "Email address", login ? "username" : "email");
    const password = login && field("password", "Password", "current-password");
    let reveal, setVisible;
    let submission = 0, visibilityRevision = 0;
    if (login) {
      reveal = button(password.parentElement, "reveal", "Show", () => {
        if (reveal.disabled || !active()) return;
        setVisible(password.type === "password");
        // Capture listeners run before the toggle. Publish before click returns.
        binding.refreshSubtree(reveal);
      });
      setVisible = show => {
        ++visibilityRevision;
        password.type = show ? "text" : "password";
        reveal.textContent = show ? "Hide" : "Show";
        reveal.setAttribute("aria-label", reveal.textContent + " password");
        reveal.setAttribute("aria-pressed", String(show));
      };
      reveal.setAttribute("aria-controls", password.id);
      setVisible(false);
      form.addEventListener("submit", () => { if (password.type !== "password") setVisible(false); }, options);
    }
    const label = login ? "Sign in" : "Send reset link";
    const feedback = append(form, "div", "feedback");
    const submit = button(feedback, "submit", label);
    const notice = append(feedback, "div", "status");
    notice.setAttribute("role", "status");
    const failure = append(feedback, "div", "error");
    failure.setAttribute("role", "alert");
    if (login) button(form, "recover", "Forgot password?", () => setMode("forgot-password"));
    else button(form, "back", "Back to sign in", () => setMode("login"));

    function update(status, message = "") {
      phase = status;
      const busy = status === "pending";
      form.dataset.gpuiState = JSON.stringify({busy, status});
      form.setAttribute("aria-busy", String(busy));
      for (const {input} of fields) input.disabled = busy;
      if (reveal) reveal.disabled = busy;
      submit.disabled = busy;
      submit.setAttribute("aria-busy", String(busy));
      submit.textContent = busy ? (login ? "Signing in…" : "Sending…") : label;
      failure.textContent = status === "error" ? message : "";
      notice.textContent = status === "error" ? "" : message;
      binding.refresh();
    }
    function active() {
      return !events.signal.aborted && form.isConnected && host.contains(root) && root.contains(form);
    }
    form.addEventListener("reset", event => {
      // Retain the submitted draft for retry while the host is working.
      if (phase === "pending" || submit.disabled) {
        event.preventDefault();
        return;
      }
      const prior = submission, priorVisibility = visibilityRevision;
      setTimeout(() => {
        if (event.defaultPrevented || !active()) return;
        if (login && priorVisibility === visibilityRevision && password.type === "text") {
          setVisible(false);
          binding.refreshSubtree(reveal);
        }
        if (prior !== submission) return;
        for (const field of fields) {
          field.code = "";
          publishFieldError(field.input, "");
          field.error.textContent = "";
          field.input.removeAttribute("aria-invalid");
        }
        update("idle");
      }, 0);
    }, options);
    form.addEventListener("submit", async () => {
      if (!active() || phase === "pending" || submit.disabled) return;
      ++submission;
      const invalid = fields.filter(field => !field.validate());
      if (invalid.length) {
        update("invalid");
        const first = invalid[0];
        if (form.getRootNode().activeElement === first.input) first.showError();
        else first.input.focus();
        return;
      }
      // Disabling a focused control can synchronously run host blur listeners.
      const payload = callback && (login ? {email:email.value, password:password.value} : {email:email.value});
      const tree = form.getRootNode();
      const previous = tree.activeElement;
      update("pending", login ? "Checking details…" : "Processing request…");
      if (!active()) return;
      // Disabling the active field can leave focus on the document. Give
      // Tab a stable starting point while a host callback is outstanding.
      const lostFocus = () => !tree.activeElement || tree.activeElement === document.body;
      const anchor = callback && previous?.disabled && form.contains(previous) &&
        (tree.activeElement === previous || lostFocus());
      if (anchor) form.focus({preventScroll:true});
      if (!active()) return;
      const restore = () => {
        if (form.contains(previous) && (anchor ? tree.activeElement === form : lostFocus())) previous.focus();
      };
      try {
        if (callback) {
          request = new AbortController();
          try {
            await callback(payload, {signal:request.signal});
          } finally {
            request = undefined;
          }
        }
      } catch {
        if (active()) {
          update("error", login ? "Unable to sign in. Try again." : "Unable to request a link. Try again.");
          restore();
        }
        return;
      }
      if (!active()) return;
      for (const {input} of fields) {
        input.value = "";
        publishFieldError(input, "");
      }
      update("success", callback
        ? (login ? "Signed in." : "If an account exists, check your email for a reset link.")
        : (login ? "Demo complete. You haven’t signed in." : "Demo complete. No email was sent."));
      restore();
    }, options);
    update("idle");
    function inspect(controlId, options) {
      const slot = slots.get(controlId);
      if (!slot || events.signal.aborted || root.parentNode !== host || root.dataset.gpuiId !== layoutId
          || main.parentNode !== root || form.parentNode !== main || form.dataset.gpuiId !== id) return null;
      const {parent, group} = slot;
      if (group && (parent.parentNode !== group || (group !== form && group.parentNode !== form))) return null;
      return inspectFormControl(form, slot, controlId, phase, options);
    }
    function errors() {
      const result = [];
      if (phase === "invalid") {
        for (const {id, code} of fields) {
          if (code && inspect(id)?.invalid) result.push({id, code});
        }
      }
      return result;
    }
    return {email, inspect, errors, destroy() {
      events.abort();
      for (const {input} of fields) {
        input.value = "";
        publishFieldError(input, "");
      }
      form.remove();
      return request;
    }};
  }

  function setMode(next) {
    checkMode(next);
    if (!view || next === mode) return;
    const old = view;
    view = null;
    mode = next;
    const pending = old.destroy();
    if (!destroyed) view = render(mode);
    const replacement = view;
    // Host abort listeners may destroy the app or change modes again.
    pending?.abort();
    if (view && view === replacement) view.email.focus();
  }
  view = render(mode);
  function inspect(controlId, options) {
    return view ? view.inspect(controlId, options) : null;
  }
  function errors() {
    return view ? view.errors() : [];
  }
  return {root, setMode, inspect, errors, destroy() {
    if (destroyed) return;
    destroyed = true;
    const old = view;
    view = null;
    const pending = old?.destroy();
    layout.destroy();
    pending?.abort();
  }};
}
