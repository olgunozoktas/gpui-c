// Apply the preference before paint. Keep the control usable without ES modules.
(() => {
  const key = "gk-docs-theme";
  const root = document.documentElement;
  let button, preview;
  function apply(mode) {
    const changed = root.dataset.theme !== mode;
    if (changed) root.dataset.theme = mode;
    if (!button) return;
    const dark = mode === "dark";
    if (preview && preview.dataset.mode !== mode) preview.dataset.mode = mode;
    if (button.id === "theme") {
      if (button.getAttribute("aria-pressed") !== String(dark)) button.setAttribute("aria-pressed", String(dark));
      const state = JSON.stringify({disabled:button.disabled, pressed:dark});
      if (button.dataset.gpuiState !== state) button.dataset.gpuiState = state;
    } else {
      const label = dark ? "Light" : "Dark";
      const current = button.textContent;
      // A response can pause in the middle of the literal "Light".
      if (current !== label && (document.readyState !== "loading" || current === "Light" || current === "Dark"))
        button.textContent = label;
    }
    if (button.dataset.gpuiTheme !== mode) button.dataset.gpuiTheme = mode;
    if (changed) window.dispatchEvent(new Event("gpui-theme"));
  }
  // A single bounded session value keeps the choice and the observed
  // persistent state together even if the next write exceeds quota.
  let memory;
  function persistent() {
    try {
      const value = localStorage.getItem(key);
      if (value === null) return "missing";
      return value === "light" || value === "dark" ? value : "invalid";
    } catch { return "blocked"; }
  }
  function session() {
    try {
      const value = sessionStorage.getItem(key);
      return value && value.length > 16 ? null : value;
    } catch { return undefined; }
  }
  function clearFallback() {
    memory = undefined;
    try { sessionStorage.removeItem(key); }
    catch {
      try { sessionStorage.setItem(key, ""); } catch {}
    }
  }
  function restore(notified = false) {
    const saved = persistent();
    const record = session();
    // A different document may have saved a newer choice while this one
    // was frozen. Unreadable storage is not evidence of a change.
    if (memory && record !== undefined && record !== memory.observed) memory = undefined;
    const temporary = memory ? memory.choice : record;
    if (temporary) {
      // Older releases stored a plain theme. Without a readable baseline
      // only a live notification can supersede that choice.
      const match = /^(light|dark)(?:@(missing|invalid|light|dark|blocked))?$/.exec(temporary);
      if (match) {
        const baseline = match[2];
        const unknown = !baseline || baseline === "blocked";
        if (saved === "blocked" || (unknown ? !notified : baseline === saved)) return apply(match[1]);
        clearFallback();
      }
    }
    if (saved !== "blocked") apply(saved === "light" ? "light" : "dark");
  }
  function toggle() {
    if (button.disabled || button.closest("[hidden],[inert],[aria-disabled=true]") ||
        (CSS.supports("selector(:modal)") ? document.querySelector("dialog:modal") : document.getElementById("finder")?.open)) return;
    const mode = root.dataset.theme === "dark" ? "light" : "dark";
    apply(mode);
    try {
      localStorage.setItem(key, mode);
      clearFallback();
    } catch {
      const choice = mode + "@" + persistent();
      try {
        sessionStorage.setItem(key, choice);
        memory = undefined;
      } catch { memory = {choice, observed:session() ?? null}; }
    }
  }
  function bind() {
    if (!button) {
      button = document.getElementById("theme-toggle") || document.getElementById("theme");
      if (!button) return;
      button.addEventListener("click", toggle);
    }
    if (button.id === "theme" || button.textContent === "Light") parsing.disconnect();
    apply(root.dataset.theme);
  }
  function ready() {
    parsing.disconnect();
    preview = document.getElementById("preview");
    // Storage notifications already update the root. Keep an early choice
    // even if neither store accepted it and an older value is readable.
    bind();
  }
  restore();
  // A streamed header may be interactive long before the rest of the page.
  const parsing = new MutationObserver(bind);
  if (document.readyState === "loading") {
    parsing.observe(root, {childList:true, characterData:true, subtree:true});
    document.addEventListener("readystatechange", ready, {once:true});
    bind();
  } else ready();
  window.addEventListener("storage", event => {
    if (event.key !== key && event.key !== null) return;
    let notified = false;
    try { notified = event.storageArea === localStorage; } catch {}
    restore(notified);
  });
  window.addEventListener("pageshow", event => {
    if (event.persisted) restore();
  });
})();
