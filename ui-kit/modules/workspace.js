import {connectControls} from "./agent.js?v=2367bc1a735351dd53714a41";
function part(parent, tag, name, text = "", classes = "") {
  const node = document.createElement(tag);
  node.dataset.gpuiPart = name;
  node.className = classes;
  node.textContent = text;
  parent.append(node);
  return node;
}

function action(parent, key, label, run) {
  const node = part(parent, "button", "action", label, "gk-control");
  node.type = "button";
  node.dataset.gpuiAction = key;
  node.onclick = run;
  return node;
}

function resize(root, publish) {
  const panes = part(root, "div", "panes", "", "gk-panes");
  part(panes, "div", "start", "Files", "gk-soft gk-p-3");
  const bar = part(panes, "div", "separator");
  part(panes, "div", "end", "Preview", "gk-soft gk-p-3");
  bar.tabIndex = 0;
  bar.dataset.gpuiAction = "resize";
  bar.setAttribute("role", "separator");
  bar.setAttribute("aria-label", "Files width");
  bar.setAttribute("aria-orientation", "vertical");
  bar.setAttribute("aria-valuemin", "30");
  bar.setAttribute("aria-valuemax", "70");
  let width;
  function set(value) {
    width = Math.max(30, Math.min(70, Math.round(value / 10) * 10));
    panes.dataset.width = width;
    bar.setAttribute("aria-valuenow", width);
    bar.setAttribute("aria-valuetext", width + "%");
    publish({width});
  }
  const rtl = () => getComputedStyle(panes).direction === "rtl";
  bar.onpointerdown = e => {
    bar.focus();
    bar.setPointerCapture(e.pointerId);
  };
  bar.onpointermove = e => {
    if (!bar.hasPointerCapture(e.pointerId)) return;
    const rect = panes.getBoundingClientRect();
    const x = rtl() ? rect.right - e.clientX : e.clientX - rect.left;
    set(100 * (x - bar.offsetWidth / 2) / (rect.width - bar.offsetWidth));
  };
  bar.onkeydown = e => {
    const step = rtl() ? -10 : 10;
    const next = {ArrowLeft:width-step, ArrowRight:width+step, Home:30, End:70}[e.key];
    if (Number.isFinite(next)) {
      e.preventDefault();
      set(next);
    }
  };
  set(50);
}

function split(root, publish) {
  const body = part(root, "div", "columns", "", "gk-columns gk-row gk-gap-2");
  const menu = part(body, "div", "sidebar", "", "gk-stack gk-gap-2");
  const detail = part(body, "div", "detail");
  detail.setAttribute("aria-live", "polite");
  const folders = ["Drafts", "Published"];
  const buttons = folders.map((name, i) => action(menu, name.toLowerCase(), name, () => select(i)));
  function select(index) {
    buttons.forEach((button, i) => button.setAttribute("aria-pressed", index === i));
    detail.textContent = ["Outline · 2 edits", "Release notes · 8 views"][index];
    publish({selected:folders[index]});
  }
  select(0);
}

function reorder(root, publish) {
  part(root, "span", "hint", "Drag a stage or use the arrow buttons.");
  const list = part(root, "ol", "list", "", "gk-stack gk-gap-2 gk-m-0 gk-p-0");
  const status = part(root, "span", "status");
  status.setAttribute("role", "status");
  let source;
  function sync() {
    const rows = [...list.children];
    rows.forEach((row, i) => {
      row.querySelector("button").disabled = i === 0;
      row.lastChild.disabled = i === rows.length - 1;
    });
    publish({order:rows.map(row => row.firstChild.textContent)});
  }
  function move(row, target, step) {
    if (!target || target === row) return;
    if (row.compareDocumentPosition(target) & Node.DOCUMENT_POSITION_FOLLOWING) target.after(row);
    else target.before(row);
    sync();
    status.textContent = row.firstChild.textContent + " moved to position " +
      ([...list.children].indexOf(row) + 1);
    if (step) {
      const buttons = row.querySelectorAll("button");
      const requested = buttons[step > 0 ? 1 : 0];
      (requested.disabled ? buttons[step > 0 ? 0 : 1] : requested).focus();
    }
  }
  for (const label of ["Plan", "Build", "Review"]) {
    const row = part(list, "li", "item", "", "gk-row gk-gap-2 gk-draggable");
    part(row, "span", "label", label, "gk-grow");
    row.draggable = true;
    row.ondragstart = e => {
      source = row;
      e.dataTransfer.setData("text/plain", label);
      e.dataTransfer.effectAllowed = "move";
    };
    row.ondragend = () => { source = null; };
    row.ondragover = e => {
      if (!source) return;
      e.preventDefault();
      row.classList.toggle("gk-drop", source !== row);
    };
    row.ondragleave = () => row.classList.remove("gk-drop");
    row.ondrop = e => {
      e.preventDefault();
      row.classList.remove("gk-drop");
      if (source) move(source, row);
      source = null;
    };
    for (const direction of ["up", "down"]) {
      const up = direction === "up";
      const button = action(row, direction + "-" + label.toLowerCase(), up ? "↑" : "↓",
        () => move(row, up ? row.previousElementSibling : row.nextElementSibling, up ? -1 : 1));
      button.setAttribute("aria-label", "Move " + label + " " + direction);
    }
  }
  sync();
}

function table(root, publish) {
  const grid = part(root, "table", "table", "", "gk-summary");
  grid.setAttribute("aria-label", "Project hours");
  const head = part(grid.createTHead(), "tr", "header");
  const body = grid.createTBody();
  const data = [["Research", 5], ["Build", 12], ["Design", 3]];
  let column, ascending;
  const names = ["Stage", "Hours"];
  const headers = names.map((name, i) => {
    const cell = part(head, "th", "heading");
    cell.scope = "col";
    action(cell, "sort-" + name.toLowerCase(), name, () => sort(i));
    return cell;
  });
  function sort(index) {
    ascending = column !== index || !ascending;
    column = index;
    const direction = ascending ? "ascending" : "descending";
    headers.forEach((cell, i) => {
      cell.removeAttribute("aria-sort");
      if (i === index) cell.setAttribute("aria-sort", direction);
    });
    data.sort((a,b) => (ascending ? 1 : -1) * (index ? a[1]-b[1] : a[0].localeCompare(b[0])));
    body.replaceChildren();
    for (const [stage, hours] of data) {
      const row = part(body, "tr", "row");
      part(row, "th", "stage", stage).scope = "row";
      part(row, "td", "hours", hours);
    }
    publish({sort:names[index], direction});
  }
  sort(0);
}

function scroll(root, publish, observe, slug) {
  const box = part(root, "div", "viewport", "", "gk-viewport gk-soft");
  box.tabIndex = 0;
  box.setAttribute("role", "region");
  box.setAttribute("aria-label", slug === "scroll" ? "Chapters" : "Pages");
  for (let i = 1; i <= 12; i++) {
    part(box, "div", "item", (slug === "scroll" ? "Chapter " : "Page ") + i, "gk-p-3");
  }
  const row = part(root, "div", "navigation", "", "gk-row gk-gap-2");
  action(row, "start", "Start", () => { box.scrollTop = 0; });
  action(row, "end", "End", () => { box.scrollTop = box.scrollHeight; });
  const value = part(row, "span", "position");
  function sync() {
    const max = box.scrollHeight - box.clientHeight;
    value.textContent = (max ? Math.round(100 * box.scrollTop / max) : 0) + "%";
    publish({offset:Math.round(box.scrollTop), max});
  }
  box.onscroll = sync;
  observe(box, sync);
  sync();
}

function toggle(root, label, update) {
  let active = false;
  const button = action(root, "toggle", label, () => {
    active = !active;
    sync();
  });
  function sync() {
    button.setAttribute("aria-pressed", active);
    update(active);
  }
  sync();
}

function title(root, publish) {
  const bar = part(root, "header", "bar", "", "gk-row gk-between gk-gap-2 gk-soft gk-p-3");
  part(bar, "strong", "document", "Notes");
  const body = part(root, "div", "body", "Project notebook");
  toggle(bar, "Minimize", minimized => {
    body.hidden = minimized;
    publish({minimized});
  });
}

function safe(root, publish) {
  const frame = part(root, "div", "frame", "", "gk-safe gk-soft");
  part(frame, "div", "content", "Content inside the safe area", "gk-panel gk-p-3");
  toggle(root, "Simulate top inset", simulated => {
    frame.classList.toggle("gk-inset", simulated);
    publish({simulated});
  });
}

function view(root, publish, observe) {
  const frame = part(root, "div", "frame", "", "gk-preview gk-soft gk-p-3");
  part(frame, "span", "corner", "Start");
  const size = part(frame, "span", "size");
  function measure() {
    const width = frame.offsetWidth, height = frame.offsetHeight;
    size.textContent = width + " × " + height + " px";
    publish({width, height, direction:frame.dir});
  }
  observe(frame, measure);
  toggle(root, "Right to left", rtl => {
    frame.dir = rtl ? "rtl" : "ltr";
    measure();
  });
}

function flow(root, publish) {
  const list = part(root, "ul", "list");
  const rows = ["Draft", "Review", "Publish"].map((name, i) => {
    const row = part(list, "li", "item", name);
    row.dataset.gpuiKey = String(i);
    return row;
  });
  const empty = part(root, "span", "empty", "No pending tasks");
  toggle(root, "Mark all complete", complete => {
    list.replaceChildren(...(complete ? [] : rows));
    list.hidden = complete;
    empty.hidden = !complete;
    publish({complete, count:list.childElementCount});
  });
}

export function mountWorkspace(host) {
  const nodes = [], observers = [];
  function observe(node, run) {
    const observer = new ResizeObserver(run);
    observer.observe(node);
    observers.push(observer);
  }
  let binding;
  function destroy() {
    binding?.destroy();
    for (const observer of observers.splice(0)) observer.disconnect();
    for (const node of nodes.splice(0)) node.remove();
  }
  function reset() {
    destroy();
    for (const [slug, label, build] of [
      ["resizable", "Resizable panels", resize], ["split-view", "Split view", split],
      ["drag-and-drop", "Drag and drop", reorder], ["table", "Table", table],
      ["title-bar", "Title bar", title], ["safe-area", "Safe area", safe],
      ["scroll", "Scroll", scroll], ["scrollbar", "Scrollbar", scroll],
      ["view", "View", view], ["control-flow", "Control flow", flow]
    ]) {
      const root = part(host, "section", "example", "", "gk-stack gk-gap-2 gk-panel gk-rounded gk-p-3");
      nodes.push(root);
      root.dataset.gpuiScope = root.dataset.gpuiComponent = slug;
      root.setAttribute("aria-label", label);
      part(root, "strong", "title", label, "gk-title");
      build(root, state => { root.dataset.gpuiState = JSON.stringify(state); }, observe, slug);
    }
    binding = connectControls(host);
  }
  reset();
  return {reset, destroy};
}
