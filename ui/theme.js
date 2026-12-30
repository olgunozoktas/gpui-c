(() => {
  try {
    const mode = localStorage.getItem("gk-docs-theme");
    if (mode === "light" || mode === "dark") document.documentElement.dataset.theme = mode;
  } catch {}
})();
