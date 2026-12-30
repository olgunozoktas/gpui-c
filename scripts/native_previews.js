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
  // Reserve the final width even while lazy account captures have no pixels.
  for (const link of document.querySelectorAll(".account-views a")) {
    const img = link.querySelector("img");
    const ratio = Number(img.getAttribute("width")) / Number(img.getAttribute("height"));
    link.style.setProperty("--capture-ratio", ratio);
  }
  sync();

  // Expose the filter before any zoom button can receive a touch.
  const catalog = document.querySelector(".native-catalog");
  const search = catalog.querySelector("#native-filter");
  const status = catalog.querySelector("[role=status]");
  const filters = catalog.querySelectorAll("[data-native-source-filter]");
  let source = "all";
  const groups = Array.from(catalog.querySelectorAll("section"), group => {
    const category = group.querySelector("h3").textContent;
    const entries = Array.from(group.querySelectorAll("[data-native-id]"), link => ({
      link, kind:link.dataset.nativeSource, terms:[category, link.dataset.nativeId, link.dataset.symbols, link.querySelector("strong").textContent].join(" ").toLowerCase()
    }));
    return {group, entries};
  });
  function filterCatalog() {
    const words = search.value.trim().toLowerCase().split(/\s+/);
    let count = 0;
    for (const {group, entries} of groups) {
      const before = count;
      for (const {link, kind, terms} of entries) {
        const hidden = (source !== "all" && kind !== source) || !words.every(word => terms.includes(word));
        if (link.hidden !== hidden) {
          link.hidden = hidden;
          link.parentElement.hidden = hidden;
        }
        if (!hidden) count++;
      }
      group.hidden = count === before;
    }
    status.textContent = count ? count + (count === 1 ? " entry" : " entries") : "No matches. Try another name.";
  }
  function selectSource(value) {
    source = value;
    for (const button of filters) {
      const pressed = button.dataset.nativeSourceFilter === value;
      button.setAttribute("aria-pressed", String(pressed));
      button.dataset.gpuiState = JSON.stringify({disabled:button.disabled, pressed});
    }
    filterCatalog();
  }
  for (const button of filters) {
    button.onclick = () => selectSource(button.dataset.nativeSourceFilter);
  }
  search.oninput = filterCatalog;
  catalog.querySelector("header").hidden = false;
  selectSource(source);

  const viewer = document.getElementById("native-viewer");
  let selected;
  window.addEventListener("gpui-theme", () => {
    sync();
    if (viewer?.open) updateImage();
  });
  if (!viewer?.showModal) return;

  const buttons = [...document.querySelectorAll("#components [data-native-zoom]")];
  const frame = viewer.querySelector(".viewer-frame");
  const previous = viewer.querySelector("[data-viewer-prev]");
  const next = viewer.querySelector("[data-viewer-next]");
  const size = viewer.querySelector("[data-viewer-size]");
  const image = new Image(760, 320);
  let opener, list, index;
  function updateImage() {
    viewer.dataset.gpuiTheme = selected.dataset.gpuiTheme;
    image.src = selected.querySelector("img").getAttribute("src");
  }
  function center() {
    if (!frame.classList.contains("actual")) return;
    frame.scrollLeft = (frame.scrollWidth - frame.clientWidth) / 2;
    frame.scrollTop = (frame.scrollHeight - frame.clientHeight) / 2;
  }
  const resize = new ResizeObserver(center);
  function step(delta) {
    index = (index + delta + list.length) % list.length;
    selected = list[index].previousElementSibling;
    viewer.dataset.nativeCurrent = selected.dataset.nativeId;
    const name = selected.querySelector("strong").textContent;
    viewer.querySelector("#viewer-title").textContent = name;
    viewer.querySelector("#viewer-count").textContent = (index + 1) + " / " + list.length;
    viewer.querySelector("a").href = selected.href;
    image.alt = name + " rendered with GPUI-C";
    updateImage();
    center();
  }
  for (const button of buttons) {
    button.hidden = false;
    button.onclick = () => {
      if (viewer.open || button.parentElement.hidden) return;
      opener = button;
      list = buttons.filter(b => !b.parentElement.hidden);
      index = list.indexOf(button);
      previous.disabled = next.disabled = list.length === 1;
      size.setAttribute("aria-pressed", "false");
      frame.classList.remove("actual");
      frame.append(image);
      step(0);
      button.focus({preventScroll:true});
      viewer.showModal();
    };
  }
  previous.onclick = () => step(-1);
  next.onclick = () => step(1);
  size.onclick = () => {
    const actual = frame.classList.toggle("actual");
    size.setAttribute("aria-pressed", String(actual));
    if (actual) {
      center();
      resize.observe(frame);
    } else {
      resize.disconnect();
    }
  };
  viewer.querySelector("[data-viewer-close]").onclick = () => viewer.close();
  viewer.onkeydown = event => {
    if (event.altKey || event.ctrlKey || event.metaKey || event.shiftKey) return;
    const dx = event.key === "ArrowLeft" ? -1 : event.key === "ArrowRight" ? 1 : 0;
    const dy = event.key === "ArrowUp" ? -1 : event.key === "ArrowDown" ? 1 : 0;
    if (!dx && !dy) return;
    if (event.target === frame && frame.classList.contains("actual") &&
        (dx ? frame.scrollWidth > frame.clientWidth : frame.scrollHeight > frame.clientHeight)) {
      // Finish panning before a quick Next click can center the next image.
      event.preventDefault();
      frame.scrollBy({left:40 * dx, top:40 * dy, behavior:"instant"});
    } else if (dx && !previous.disabled) {
      event.preventDefault();
      step(dx);
    }
  };
  viewer.onclick = event => {
    if (event.target !== viewer) return;
    const r = viewer.getBoundingClientRect();
    if (event.clientX < r.left || event.clientX > r.right ||
        event.clientY < r.top || event.clientY > r.bottom) viewer.close();
  };
  viewer.onclose = () => {
    if (viewer.open) return;
    resize.disconnect();
    image.remove();
    image.removeAttribute("src");
    delete viewer.dataset.nativeCurrent;
    delete viewer.dataset.gpuiTheme;
    if (document.activeElement === document.body && opener.isConnected && !opener.parentElement.hidden)
      opener.focus({preventScroll:true});
  };
})();
