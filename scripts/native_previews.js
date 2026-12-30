// Keep previews functional while the interactive docs module is loading.
(() => {
  const previews = document.querySelectorAll(".native-guide [data-light][data-dark]");
  function sync() {
    const theme = document.documentElement.dataset.theme === "light" ? "light" : "dark";
    for (const preview of previews) {
      const src = preview.dataset[theme];
      const link = preview.matches("a") ? preview : preview.closest("a");
      const image = preview === link ? preview.querySelector("img") : preview;
      if (preview === link && link.getAttribute("href") !== src) link.setAttribute("href", src);
      if (image.getAttribute("src") !== src) image.src = src;
      link.dataset.gpuiTheme = theme;
    }
  }
  window.addEventListener("gpui-theme", sync);
  sync();
})();
