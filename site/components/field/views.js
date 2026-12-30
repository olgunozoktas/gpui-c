// Ordinary fragment links and stacked panels work without scripting.
(() => {
  const root = document.getElementById("field-views");
  const list = root.querySelector(".field-tabs");
  const tabs = [...list.querySelectorAll("a")];
  const panels = tabs.map(tab => document.getElementById(tab.hash.slice(1)));
  let active = 0;

  function render() {
    const theme = document.documentElement.dataset.theme === "light" ? "light" : "dark";
    const panel = panels[active];
    root.dataset.gpuiPlatform = panel.id.slice(6);
    for (const image of panel.querySelectorAll("img[data-light]")) {
      const path = image.dataset[theme];
      if (image.getAttribute("src") !== path) image.src = path;
      const link = image.closest("a");
      const ratio = image.getAttribute("width") / image.getAttribute("height");
      link.style.setProperty("--frame-width", 440 * ratio + "px");
      link.setAttribute("href", path);
      link.dataset.gpuiTheme = image.dataset.light === image.dataset.dark ? "fixed" : theme;
    }
  }
  function stop(index) {
    tabs.forEach((tab, i) => tab.tabIndex = i === index ? 0 : -1);
  }
  function focusTab(tab) {
    tab.focus({preventScroll:true});
    tab.scrollIntoView({block:"nearest", inline:"nearest", behavior:"instant"});
  }
  function select(index) {
    const refocus = panels[active].contains(document.activeElement) ||
      list.contains(document.activeElement);
    active = index;
    stop(active);
    tabs.forEach((tab, i) => {
      tab.setAttribute("aria-selected", String(i === active));
      panels[i].hidden = i !== active;
    });
    render();
    if (refocus) tabs[active].focus({preventScroll:true});
  }
  function restore(event) {
    const index = tabs.findIndex(tab => tab.hash === location.hash);
    if (index >= 0 || !location.hash) {
      select(Math.max(0, index));
      // Chromium can drop focus on the body during fragment traversal.
      if (event?.type === "hashchange" && document.activeElement === document.body) {
        const tab = tabs[active];
        const rect = tab.getBoundingClientRect();
        if (rect.bottom > 0 && rect.top < innerHeight) focusTab(tab);
      }
      return;
    }
    // Keep section URLs shareable. Store only the platform in this entry.
    const saved = tabs.findIndex(tab => tab.hash === history.state?.gpuiFieldTab);
    if (saved < 0) {
      history.replaceState({...history.state, gpuiFieldTab:tabs[active].hash}, "");
    }
    select(saved < 0 ? active : saved);
  }

  list.setAttribute("role", "tablist");
  tabs.forEach((tab, i) => {
    tab.setAttribute("role", "tab");
    tab.setAttribute("aria-controls", panels[i].id);
    tab.dataset.gpuiAction = "activate";
    panels[i].setAttribute("role", "tabpanel");
    panels[i].setAttribute("aria-labelledby", tab.id);
    tab.addEventListener("click", event => {
      if (event.button || event.ctrlKey || event.altKey || event.metaKey || event.shiftKey) return;
      event.preventDefault();
      if (location.hash !== tab.hash) history.pushState(null, "", tab.hash);
      select(i);
    });
    tab.addEventListener("keydown", event => {
      if (event.ctrlKey || event.altKey || event.metaKey || event.shiftKey) return;
      if (event.key === " ") {
        event.preventDefault();
        tab.click();
        return;
      }
      const next = {ArrowLeft:(i + tabs.length - 1) % tabs.length, ArrowRight:(i + 1) % tabs.length,
                    Home:0, End:tabs.length - 1}[event.key];
      if (!Number.isInteger(next)) return;
      event.preventDefault();
      stop(next);
      focusTab(tabs[next]);
    });
  });
  list.addEventListener("focusout", event => {
    if (!list.contains(event.relatedTarget)) stop(active);
  });
  restore();
  window.addEventListener("gpui-theme", render);
  window.addEventListener("hashchange", restore);
  window.addEventListener("pageshow", restore);
})();
