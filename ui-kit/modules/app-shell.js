import {connectControls} from "./agent.js?v=85807da924480b2636bd35b7";

let sequence = 0;
const paths = {
  people:"M15 20v-2a6 6 0 0 0-12 0v2M12.5 7a3.5 3.5 0 1 1-7 0 3.5 3.5 0 1 1 7 0M16 4a3.5 3.5 0 0 1 0 6.5M17 13a6 6 0 0 1 4 5v2",
  grid:"M3 3h7v7H3z M14 3h7v7h-7z M3 14h7v7H3z M14 14h7v7h-7z",
  layers:"M2 8l10-5 10 5-10 5z M2 12l10 5 10-5 M2 16l10 5 10-5",
  list:"M8 5h13M8 12h13M8 19h13M3 5h.5M3 12h.5M3 19h.5",
  menu:"M3 6h18M3 12h18M3 18h18",
  page:"M5 3h10l4 4v14H5z M9 12h6M9 16h5"
};

function icon(name) {
  const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
  const path = document.createElementNS(svg.namespaceURI, "path");
  path.setAttribute("d", paths[name]);
  svg.setAttribute("viewBox", "0 0 24 24");
  svg.setAttribute("aria-hidden", "true");
  svg.append(path);
  return svg;
}

/** Keys are public application slugs. Keep private data in the content slot. */
export function mountAppShell(host, {
  title = "Workspace", items, active, onChange = () => {}, menuLabel = "Menu"
} = {}) {
  const valid = value => typeof value === "string" && !!value.trim();
  if (!valid(title) || !valid(menuLabel) || !Array.isArray(items) || typeof onChange !== "function")
    throw new TypeError("Provide a title, menu label, destinations and change handler");
  const destinations = new Map();
  for (const {key, label, disabled = false, icon = "page"} of items) {
    if (typeof key !== "string" || !/^[a-z][a-z0-9-]{0,63}$/.test(key) || destinations.has(key)
      || !valid(label) || typeof disabled !== "boolean" || typeof icon !== "string" || !Object.hasOwn(paths, icon))
      throw new RangeError("Invalid or duplicate destination");
    destinations.set(key, {label, disabled, icon});
    if (active === undefined && !disabled) active = key;
  }
  if (destinations.get(active)?.disabled !== false) throw new RangeError("Choose an enabled destination");

  const id = "app-shell-" + ++sequence;
  const lifetime = new AbortController();
  const {signal} = lifetime;
  function part(parent, tag, name, text = "") {
    const el = document.createElement(tag);
    el.dataset.gpuiPart = name;
    el.className = "gk-app-" + name;
    el.textContent = text;
    parent.append(el);
    return el;
  }
  const root = part(host, "section", "root");
  root.dataset.gpuiComponent = root.dataset.gpuiScope = "app-shell";
  root.dataset.gpuiId = id;
  const rail = part(root, "div", "rail");
  const bar = part(rail, "div", "bar");
  const brand = part(bar, "strong", "brand", title);
  brand.id = id + "-brand";
  root.setAttribute("aria-labelledby", brand.id);
  brand.prepend(icon("layers"));
  const toggle = part(bar, "button", "toggle", menuLabel);
  toggle.type = "button";
  toggle.dataset.gpuiId = id + "-toggle";
  toggle.dataset.gpuiAction = "toggle";
  toggle.prepend(icon("menu"));
  const nav = part(rail, "nav", "navigation");
  nav.id = id + "-nav";
  nav.setAttribute("aria-labelledby", brand.id);
  toggle.setAttribute("aria-controls", nav.id);
  for (const [key, item] of destinations) {
    const button = item.button = part(nav, "button", "destination", item.label);
    button.type = "button";
    button.prepend(icon(item.icon));
    button.disabled = item.disabled;
    button.dataset.gpuiId = id + "-item-" + key;
    button.dataset.gpuiAction = "navigate";
    if (key === active) button.setAttribute("aria-current", "page");
    button.addEventListener("click", () => {
      if (nav.hidden || !root.isConnected) return;
      choose(key, true);
    }, {signal});
  }
  const pane = part(root, "div", "pane");
  const heading = part(pane, "h2", "heading", destinations.get(active).label);
  heading.tabIndex = -1;
  heading.dataset.gpuiId = id + "-heading";
  heading.dataset.gpuiAction = "focus";
  const main = part(pane, "div", "main");

  let compact, open = false;
  function publish() {
    nav.hidden = compact && !open;
    toggle.hidden = !compact;
    toggle.setAttribute("aria-expanded", String(!nav.hidden));
    root.dataset.gpuiState = JSON.stringify({active, compact, expanded:!nav.hidden});
  }
  function resize(width) {
    if (signal.aborted || compact === (width < 600)) return;
    const focus = root.getRootNode().activeElement;
    compact = width < 600;
    open = false;
    root.dataset.compact = String(compact);
    publish();
    if (compact && nav.contains(focus)) toggle.focus();
    if (!compact && focus === toggle) destinations.get(active).button.focus();
  }
  function choose(key, fromNav) {
    const next = destinations.get(key);
    if (signal.aborted || !root.isConnected || !root.contains(nav) || !next
      || !nav.contains(next.button) || next.disabled || next.button.matches(":disabled")) return false;
    const changed = active !== key;
    if (changed) {
      destinations.get(active).button.removeAttribute("aria-current");
      active = key;
      next.button.setAttribute("aria-current", "page");
      heading.textContent = next.label;
    }
    const moveFocus = compact && open && (fromNav || rail.contains(root.getRootNode().activeElement));
    open = false;
    publish();
    if (moveFocus) heading.focus();
    else if (fromNav) next.button.focus();
    if (changed) onChange(active);
    return true;
  }
  toggle.addEventListener("click", () => {
    if (!compact || !root.isConnected || !root.contains(toggle)) return;
    open = !open;
    publish();
    toggle.focus();
  }, {signal});
  rail.addEventListener("keydown", event => {
    if (event.key !== "Escape" || !open || event.defaultPrevented) return;
    event.preventDefault();
    open = false;
    publish();
    toggle.focus();
  }, {signal});
  resize(root.offsetWidth);
  const observer = new ResizeObserver(([entry]) => resize(entry.borderBoxSize[0].inlineSize));
  observer.observe(root, {box:"border-box"});
  // Children in main own their bindings. Never infer metadata from caller inputs.
  const controls = connectControls(rail);
  const titleBinding = connectControls(heading);
  return {root, main, select:key => choose(key, false), destroy() {
    lifetime.abort();
    observer.disconnect();
    controls.destroy();
    titleBinding.destroy();
    root.remove();
  }};
}
