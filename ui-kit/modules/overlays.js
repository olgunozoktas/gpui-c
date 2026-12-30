import {connectControls} from "./agent.js?v=63ccbfe975938afd28f7b1c0";
// Native popovers keep floating content in the owning component's DOM subtree.
let instance = 0;

function add(parent, tag, part, text = "", classes = "") {
  const node = document.createElement(tag);
  node.dataset.gpuiPart = part;
  node.textContent = text;
  node.className = classes;
  parent.append(node);
  return node;
}

function example(host, slug, title) {
  const root = add(host, "section", "example", "", "gk-stack gk-gap-2 gk-panel gk-rounded gk-p-3");
  root.dataset.gpuiComponent = root.dataset.gpuiScope = slug;
  root.setAttribute("aria-label", title);
  add(root, "strong", "title", title, "gk-title");
  return {root, sync(state) { root.dataset.gpuiState = JSON.stringify(state); }};
}

function button(parent, action, label, run) {
  const item = add(parent, "button", "action", label, "gk-control");
  item.type = "button";
  item.dataset.gpuiAction = action;
  item.onclick = run;
  return item;
}

function avatar(host) {
  const {root, sync} = example(host, "avatar", "Avatar");
  const row = add(root, "div", "group", "", "gk-row gk-gap-2");
  const people = ["Ada Lee", "Eli Kim", "Noa Fox", "Sol Wu"];
  const faces = people.map(name => {
    const face = add(row, "span", "avatar", name.split(" ").map(word => word[0]).join(""), "gk-face");
    face.setAttribute("role", "img");
    face.setAttribute("aria-label", name);
    return face;
  });
  let expanded = false, loaded = false;
  const more = button(row, "expand", "+2", () => { expanded = !expanded; render(); });
  const image = add(faces[0], "img", "image");
  image.alt = "";
  image.hidden = true;
  image.onload = () => { loaded = true; render(); };
  image.onerror = () => { loaded = false; render(); };
  image.src = "data:image/svg+xml," + encodeURIComponent(
    '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 40 40"><rect width="40" height="40" fill="#c3dfff"/><circle cx="20" cy="15" r="8" fill="#304584"/><circle cx="20" cy="40" r="15" fill="#304584"/></svg>');
  function render() {
    image.hidden = !loaded;
    faces[2].hidden = faces[3].hidden = !expanded;
    more.textContent = expanded ? "Less" : "+2";
    more.setAttribute("aria-label", expanded ? "Show fewer people" : "Show two more people");
    more.setAttribute("aria-expanded", expanded);
    sync({expanded, loaded, visible:expanded ? 4 : 2});
  }
  render();
}

function floating(parent, kind) {
  const node = add(parent, "div", kind, "", "gk-floating gk-panel gk-rounded gk-p-3");
  node.popover = "auto";
  return node;
}

function preview(host, tooltip, prefix) {
  const {root, sync} = tooltip ? example(host, "tooltip", "Tooltip") :
    example(host, "hover-card", "Hover card");
  const trigger = button(root, "toggle", tooltip ? "Pin" : "@ada");
  const panel = floating(root, tooltip ? "hint" : "preview");
  let timer, pinned = false;
  function publish() {
    const open = panel.matches(":popover-open");
    if (tooltip) {
      trigger.setAttribute("aria-pressed", pinned);
      trigger.textContent = pinned ? "Unpin" : "Pin";
      panel.textContent = pinned ? "Remove from favorites" : "Add to favorites";
      sync({open, pinned});
    } else {
      trigger.setAttribute("aria-expanded", open);
      sync({open});
    }
  }
  function close() {
    clearTimeout(timer);
    panel.hidePopover();
  }
  function open() {
    clearTimeout(timer);
    if (trigger.isConnected && !panel.matches(":popover-open")) panel.showPopover({source:trigger});
  }
  trigger.onpointerenter = event => {
    clearTimeout(timer);
    if (event.pointerType === "mouse") timer = setTimeout(open, tooltip ? 500 : 600);
  };
  trigger.onpointerleave = event => {
    clearTimeout(timer);
    if (event.pointerType === "mouse") timer = setTimeout(close, tooltip ? 0 : 300);
  };
  if (tooltip) {
    panel.id = prefix + "-tip";
    panel.setAttribute("role", "tooltip");
    trigger.setAttribute("aria-describedby", panel.id);
    trigger.onfocus = () => { if (trigger.matches(":focus-visible")) open(); };
    trigger.onblur = trigger.onpointerdown = close;
    trigger.onclick = () => { close(); pinned = !pinned; publish(); };
  } else {
    add(panel, "strong", "name", "Ada Lee");
    add(panel, "div", "description", "Maintainer · Interface design");
    panel.onpointerenter = () => clearTimeout(timer);
    panel.onpointerleave = () => { timer = setTimeout(close, 300); };
    trigger.onclick = () => panel.matches(":popover-open") ? close() : open();
  }
  panel.ontoggle = publish;
  publish();
}

function link(host, target) {
  const {root, sync} = example(host, "link", "Link");
  const anchor = add(root, "a", "link", "Jump to navigation stack", "gk-jump");
  anchor.dataset.gpuiAction = "navigate";
  anchor.setAttribute("role", "link");
  let disabled = false, visits = 0;
  anchor.onclick = () => {
    if (!disabled) { visits++; render(); }
  };
  anchor.onkeydown = event => {
    if (event.key === " " && !disabled) { event.preventDefault(); anchor.click(); }
  };
  const toggle = button(root, "toggle", "Disable", () => { disabled = !disabled; render(); });
  function render() {
    if (disabled) anchor.removeAttribute("href");
    else anchor.href = "#" + target;
    anchor.setAttribute("aria-disabled", disabled);
    toggle.textContent = disabled ? "Enable" : "Disable";
    sync({disabled, visits});
  }
  render();
}

function stack(host, id) {
  const {root, sync} = example(host, "nav-stack", "Navigation stack");
  root.id = id;
  root.tabIndex = -1;
  const title = add(root, "output", "page");
  let depth = 1;
  const pages = ["Library", "Design", "Color palettes"];
  const forward = button(root, "push", "", () => move(1));
  const back = button(root, "pop", "Back", () => move(-1));
  function move(step) {
    depth += step;
    title.value = pages.slice(0, depth).join(" / ");
    forward.hidden = depth === pages.length;
    forward.textContent = pages[depth] || "";
    back.hidden = depth === 1;
    if (step) (forward.hidden ? back : forward).focus();
    sync({depth, index:depth-1});
  }
  root.onkeydown = event => {
    if (event.key === "Escape" && depth > 1) { event.preventDefault(); move(-1); }
  };
  move(0);
}

function overlay(host) {
  const {root, sync} = example(host, "overlay", "Overlay");
  const trigger = button(root, "toggle", "Show details");
  const panel = floating(root, "overlay");
  trigger.popoverTargetElement = panel;
  add(panel, "p", "description", "All files are up to date.");
  button(panel, "close", "Dismiss", () => { panel.hidePopover(); trigger.focus(); });
  panel.ontoggle = () => sync({open:panel.matches(":popover-open")});
  sync({open:false});
}

function menu(host) {
  const {root, sync} = example(host, "menu", "Context menu");
  const trigger = button(root, "open", "File actions");
  const status = add(root, "output", "status", "Draft");
  const main = floating(root, "menu");
  let selected = "draft";
  const duplicate = button(main, "duplicate", "Duplicate", () => choose("copy", "Draft copy"));
  const move = button(main, "move", "Move to ›");
  const sub = floating(main, "submenu");
  const work = button(sub, "work", "Work", () => choose("work", "Moved to Work"));
  const home = button(sub, "home", "Home", () => choose("home", "Moved to Home"));
  function choose(value, label) {
    selected = value;
    status.value = label;
    main.hidePopover();
    trigger.focus();
  }
  function render() {
    const open = main.matches(":popover-open");
    const nested = sub.matches(":popover-open");
    trigger.setAttribute("aria-expanded", open);
    move.setAttribute("aria-expanded", nested);
    sync({open, nested, selected});
  }
  function bind(panel, owner, items) {
    owner.setAttribute("aria-haspopup", "menu");
    panel.setAttribute("role", "menu");
    panel.setAttribute("aria-label", owner.textContent);
    for (const item of items) {
      item.setAttribute("role", "menuitem");
      item.tabIndex = -1;
    }
    function show(index) {
      if (!panel.matches(":popover-open")) panel.showPopover({source:owner});
      items[index].focus();
    }
    owner.onclick = () => panel.matches(":popover-open") ? panel.hidePopover() : show(0);
    owner.onkeydown = event => {
      if (panel === main ? ["ArrowDown","ArrowUp","ContextMenu"].includes(event.key) ||
          (event.shiftKey && event.key === "F10") : event.key === "ArrowRight") {
        event.preventDefault();
        event.stopPropagation();
        show(event.key === "ArrowUp" ? items.length-1 : 0);
      }
    };
    panel.onkeydown = event => {
      event.stopPropagation();
      const i = items.indexOf(event.target);
      const n = items.length;
      const next = {ArrowDown:(i+1)%n, ArrowUp:(i+n-1)%n, Home:0, End:n-1}[event.key];
      if (Number.isInteger(next)) {
        event.preventDefault();
        items[next].focus();
      } else if (event.key === "Escape" || (panel === sub && event.key === "ArrowLeft")) {
        event.preventDefault();
        panel.hidePopover();
        owner.focus();
      } else if (event.key === "Tab") {
        main.hidePopover();
        trigger.focus();
      }
    };
    panel.ontoggle = render;
    return show;
  }
  const showMenu = bind(main, trigger, [duplicate, move]);
  bind(sub, move, [work, home]);
  trigger.oncontextmenu = event => { event.preventDefault(); showMenu(0); };
  render();
}

export function mountOverlays(host) {
  const prefix = "gk-overlays-" + ++instance;
  avatar(host);
  preview(host, false, prefix);
  link(host, prefix + "-stack");
  menu(host);
  stack(host, prefix + "-stack");
  overlay(host);
  preview(host, true, prefix);
  return connectControls(host);
}
