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
  sync();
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
    frame.scrollLeft = (frame.scrollWidth - frame.clientWidth) / 2;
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
      viewer.showModal();
    };
  }
  previous.onclick = () => step(-1);
  next.onclick = () => step(1);
  size.onclick = () => {
    size.setAttribute("aria-pressed", String(frame.classList.toggle("actual")));
    frame.scrollLeft = (frame.scrollWidth - frame.clientWidth) / 2;
  };
  viewer.querySelector("[data-viewer-close]").onclick = () => viewer.close();
  viewer.onkeydown = event => {
    if (event.altKey || event.ctrlKey || event.metaKey || event.shiftKey || previous.disabled ||
        (event.target === frame && frame.scrollWidth > frame.clientWidth)) return;
    if (event.key === "ArrowLeft" || event.key === "ArrowRight") {
      event.preventDefault();
      step(event.key === "ArrowLeft" ? -1 : 1);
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
    image.remove();
    image.removeAttribute("src");
    delete viewer.dataset.nativeCurrent;
    delete viewer.dataset.gpuiTheme;
    opener.focus({preventScroll:true});
  };
})();
