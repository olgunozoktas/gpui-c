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
    if (preview) preview.dataset.mode = mode;
    if (button.id === "theme") {
      button.setAttribute("aria-pressed", String(dark));
      button.dataset.gpuiState = JSON.stringify({disabled:button.disabled, pressed:dark});
    } else {
      button.textContent = dark ? "Light" : "Dark";
    }
    button.dataset.gpuiTheme = mode;
    if (changed) window.dispatchEvent(new Event("gpui-theme"));
  }
  function restore() {
    try {
      apply(localStorage.getItem(key) === "light" ? "light" : "dark");
    } catch { apply(root.dataset.theme); }
  }
  restore();
  document.addEventListener("readystatechange", () => {
    button = document.getElementById("theme-toggle") || document.getElementById("theme");
    if (!button) return;
    preview = document.getElementById("preview");
    restore();
    button.addEventListener("click", () => {
      const mode = root.dataset.theme === "dark" ? "light" : "dark";
      apply(mode);
      try { localStorage.setItem(key, mode); } catch {}
    });
  }, {once:true});
  window.addEventListener("storage", event => {
    if (event.key === key || event.key === null) restore();
  });
  window.addEventListener("pageshow", event => {
    if (event.persisted) restore();
  });
})();
