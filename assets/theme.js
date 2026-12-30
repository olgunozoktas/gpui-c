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
  function clearFallback() {
    try { sessionStorage.removeItem(key); } catch {}
  }
  function restore() {
    // A rejected write can leave a readable but stale persistent value.
    let temporary;
    try { temporary = sessionStorage.getItem(key); } catch {}
    if (temporary === "light" || temporary === "dark") return apply(temporary);
    let saved;
    try { saved = localStorage.getItem(key); } catch { return apply(root.dataset.theme); }
    apply(saved === "light" ? "light" : "dark");
  }
  function toggle() {
    if (button.disabled || button.closest("[hidden],[inert],[aria-disabled=true]") ||
        document.getElementById("finder")?.open) return;
    const mode = root.dataset.theme === "dark" ? "light" : "dark";
    apply(mode);
    try {
      localStorage.setItem(key, mode);
      clearFallback();
    } catch {
      try { sessionStorage.setItem(key, mode); } catch {}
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
    try {
      if (event.storageArea === localStorage) clearFallback();
    } catch {}
    restore();
  });
  window.addEventListener("pageshow", event => {
    if (event.persisted) restore();
  });
})();
