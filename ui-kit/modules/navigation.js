import { connectControls } from "./agent.js?v=63ccbfe975938afd28f7b1c0";
function part(parent, tag, name, text = "", classes = "") {
  const node = document.createElement(tag);
  node.dataset.gpuiPart = name;
  node.textContent = text;
  node.className = classes;
  parent.append(node);
  return node;
}

function example(host, slug, title) {
  const root = part(host, "section", "example", "", "gk-stack gk-gap-2 gk-panel gk-rounded gk-p-3");
  root.dataset.gpuiScope = root.dataset.gpuiComponent = slug;
  root.setAttribute("aria-label", title);
  part(root, "strong", "title", title, "gk-title");
  return {root, publish(state) { root.dataset.gpuiState = JSON.stringify(state); }};
}

function button(parent, action, label, run) {
  const node = part(parent, "button", "action", label, "gk-control");
  node.type = "button";
  node.dataset.gpuiAction = action;
  node.onclick = run;
  return node;
}

function group(parent, role, label, axis = "row") {
  const node = part(parent, "div", role, "", "gk-" + axis + " gk-gap-2");
  node.setAttribute("role", role);
  node.setAttribute("aria-label", label);
  return node;
}

// Keep one tab stop in a composite, including after pointer selection.
function rove(parent, items, vertical = false) {
  const keys = vertical ? ["ArrowUp", "ArrowDown"] : ["ArrowLeft", "ArrowRight"];
  items.forEach((item, i) => {
    item.tabIndex = i ? -1 : 0;
    item.onfocus = () => {
      for (const other of items) other.tabIndex = other === item ? 0 : -1;
    };
  });
  parent.addEventListener("keydown", event => {
    const visible = items.filter(item => !item.hidden);
    const i = visible.indexOf(event.target);
    const n = visible.length;
    const next = {Home:0, End:n-1, [keys[0]]:(i+n-1)%n, [keys[1]]:(i+1)%n}[event.key];
    if (i < 0 || !Number.isInteger(next)) return;
    event.preventDefault();
    visible[next].focus();
  });
}

function pagination(host) {
  const {root, publish} = example(host, "pagination", "Pagination");
  const nav = group(root, "navigation", "Result pages");
  let page = 1;
  const previous = button(nav, "previous", "Previous", () => show(page-1));
  const pages = [1,2,3].map(n => button(nav, "page-" + n, String(n), () => show(n)));
  const next = button(nav, "next", "Next", () => show(page+1));
  const status = part(root, "output", "status");
  function show(n) {
    page = n;
    pages.forEach((item, i) => item.setAttribute("aria-current", i+1 === n ? "page" : "false"));
    previous.disabled = n === 1;
    next.disabled = n === pages.length;
    status.value = `Results ${10*n-9}–${10*n} of 30`;
    publish({page, pages:pages.length});
  }
  show(page);
}

function toolbar(host) {
  const {root, publish} = example(host, "toolbar", "Toolbar");
  const bar = group(root, "toolbar", "Formatting");
  const preview = part(root, "div", "preview");
  const state = {bold:false, italic:false, underline:false};
  const items = Object.keys(state).map(key => {
    const item = button(bar, key, key[0].toUpperCase() + key.slice(1), () => {
      state[key] = !state[key];
      render();
    });
    return item;
  });
  function render() {
    preview.replaceChildren();
    let text = preview;
    ["b","i","u"].forEach((tag, i) => {
      const active = state[items[i].dataset.gpuiAction];
      items[i].setAttribute("aria-pressed", active);
      if (active) text = part(text, tag, "format");
    });
    text.textContent = "The quick brown fox";
    publish(state);
  }
  rove(bar, items);
  render();
}

function disclosure(host) {
  const {root, publish} = example(host, "collapsible", "Collapsible");
  const details = part(root, "details", "content");
  part(details, "summary", "trigger", "Keyboard shortcuts", "gk-control");
  part(details, "p", "description", "Use Tab to move between controls and Shift + Tab to go back.");
  details.ontoggle = () => publish({open:details.open});
  publish({open:false});
}

function popup(host, menu) {
  const {root, publish} = menu ? example(host, "menu-button", "Menu button") :
    example(host, "popover", "Popover");
  const trigger = button(root, "toggle", menu ? "Sort by" : "Show tips");
  const panel = part(root, "div", "popup", "", "gk-panel gk-rounded gk-p-3");
  panel.popover = "auto";
  trigger.popoverTargetElement = panel;
  let selected = 0;
  const sync = () => {
    const open = panel.matches(":popover-open");
    trigger.setAttribute("aria-expanded", open);
    publish(menu ? {open, selected} : {open});
  };
  panel.ontoggle = sync;
  if (menu) {
    trigger.setAttribute("aria-haspopup", "menu");
    const list = group(panel, "menu", "Sort by", "stack");
    const status = part(root, "output", "selection", "Name");
    const items = ["Name", "Size", "Date"].map((label, i) => {
      const item = button(list, "sort-" + i, label, () => {
        selected = i;
        status.value = label;
        items.forEach((node, j) => node.setAttribute("aria-checked", j === i));
        panel.hidePopover();
        trigger.focus();
      });
      item.setAttribute("role", "menuitemradio");
      item.setAttribute("aria-checked", i === selected);
      return item;
    });
    rove(list, items, true);
    trigger.onkeydown = event => {
      if (!["ArrowDown","ArrowUp"].includes(event.key)) return;
      event.preventDefault();
      panel.showPopover();
      items[event.key === "ArrowUp" ? items.length-1 : 0].focus();
    };
    panel.ontoggle = () => {
      sync();
      if (panel.matches(":popover-open") && !panel.contains(document.activeElement)) items[0].focus();
    };
    list.onfocusout = event => {
      if (event.relatedTarget && !list.contains(event.relatedTarget)) panel.hidePopover();
    };
  } else {
    part(panel, "p", "description", "Press Escape to dismiss this tip.");
    button(panel, "close", "Close", () => panel.hidePopover());
  }
  sync();
}

function tree(host) {
  const {root, publish} = example(host, "tree", "Tree");
  const files = group(root, "tree", "Project files", "stack");
  let expanded = true, selected = 0;
  const items = ["Source", "main.c", "theme.c", "README"].map((label, i) => {
    const item = button(files, "select-" + i, label, () => {
      selected = i;
      if (!i) expanded = !expanded;
      render();
    });
    item.setAttribute("role", "treeitem");
    item.setAttribute("aria-level", i === 1 || i === 2 ? 2 : 1);
    return item;
  });
  function render() {
    items[0].textContent = expanded ? "▾ Source" : "▸ Source";
    items[0].setAttribute("aria-expanded", expanded);
    items[1].hidden = items[2].hidden = !expanded;
    items.forEach((item, i) => item.setAttribute("aria-selected", i === selected));
    publish({expanded, selected});
  }
  rove(files, items, true);
  files.onkeydown = event => {
    const i = items.indexOf(event.target);
    if (!["ArrowLeft","ArrowRight"].includes(event.key)) return;
    event.preventDefault();
    const right = event.key === "ArrowRight";
    if (i === 0 && expanded !== right) items[0].click();
    else if (!i && right) items[1].focus();
    else if ((i === 1 || i === 2) && !right) items[0].focus();
  };
  render();
}

function carousel(host) {
  const {root, publish} = example(host, "carousel", "Carousel");
  root.setAttribute("aria-roledescription", "carousel");
  const slide = part(root, "output", "slide", "", "gk-soft gk-rounded gk-p-3");
  const slides = ["Dawn", "Noon", "Dusk"];
  const bar = group(root, "group", "Slide controls");
  let index = 0;
  function move(delta) {
    index = (index + delta + slides.length) % slides.length;
    slide.value = `${index+1} of ${slides.length} · ${slides[index]}`;
    publish({index, count:slides.length});
  }
  button(bar, "previous", "Previous", () => move(-1));
  button(bar, "next", "Next", () => move(1));
  move(0);
}

function modal(host, alert) {
  const {root, publish} = alert ? example(host, "alert-dialog", "Alert dialog") :
    example(host, "sheet", "Sheet");
  const title = alert ? "Clear recent files?" : "View options";
  const trigger = button(root, "open", alert ? "Clear history" : title, () => {
    dialog.showModal();
    sync();
  });
  trigger.setAttribute("aria-haspopup", "dialog");
  const dialog = part(root, "dialog", "dialog", "", "gk-panel gk-rounded gk-p-5" + (alert ? "" : " gk-sheet"));
  dialog.setAttribute("aria-label", title);
  if (alert) dialog.setAttribute("role", "alertdialog");
  part(dialog, "p", "heading", title, "gk-title");
  const bar = group(dialog, "group", "Actions");
  const status = part(root, "output", "status");
  let cleared = false, compact = false;
  function sync() {
    const open = dialog.open;
    status.value = alert ? (cleared ? "No recent files" : "3 recent files") :
      (compact ? "Compact view" : "Comfortable view");
    publish(alert ? {open, cleared} : {open, compact});
  }
  if (alert) {
    button(bar, "cancel", "Cancel", () => dialog.close());
    button(bar, "confirm", "Clear", () => {
      cleared = true;
      dialog.close();
    });
  } else {
    const toggle = button(bar, "compact", "Compact view", () => {
      compact = !compact;
      toggle.setAttribute("aria-pressed", compact);
      sync();
    });
    toggle.setAttribute("aria-pressed", false);
    button(bar, "close", "Close", () => dialog.close());
  }
  dialog.onclose = sync;
  sync();
}

export function mountNavigation(host) {
  pagination(host);
  toolbar(host);
  popup(host, true);
  disclosure(host);
  popup(host, false);
  tree(host);
  carousel(host);
  modal(host, true);
  modal(host, false);
  return connectControls(host);
}
