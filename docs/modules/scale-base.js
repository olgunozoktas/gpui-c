import { connectControls } from "./agent.js?v=77c2a9074bcdbf2d1fadafaa";

// Resolve ownership at reset time, including mounts inserted after creation.
// One listener per tree, with no strong references from the tree to sliders.
const resetHandlers = new WeakMap();
const resetScopes = new WeakMap();
function routeReset(event) {
  if (!event.isTrusted || !(event.target instanceof HTMLFormElement)) return;
  const fields = Object.getOwnPropertyDescriptor(HTMLFormElement.prototype, "elements").get.call(event.target);
  for (const field of fields) resetHandlers.get(field)?.(event);
}

export function watchReset(input, handler, signal) {
  const tree = input.getRootNode();
  const scope = tree instanceof ShadowRoot ? tree : input.ownerDocument;
  const count = resetScopes.get(scope) || 0;
  if (!count) scope.addEventListener("reset", routeReset, true);
  resetScopes.set(scope, count + 1);
  resetHandlers.set(input, handler);
  signal.addEventListener("abort", () => {
    resetHandlers.delete(input);
    const remaining = resetScopes.get(scope) - 1;
    if (remaining) resetScopes.set(scope, remaining);
    else {
      scope.removeEventListener("reset", routeReset, true);
      resetScopes.delete(scope);
    }
  }, {once:true});
}

export function part(parent, tag, name, classes = "", text = "") {
  const node = document.createElement(tag);
  node.dataset.gpuiPart = name;
  node.className = classes;
  node.textContent = text;
  parent.append(node);
  return node;
}

export function card(host, kind, scope, label) {
  const root = part(host, "section", "root", "gk-stack gk-gap-4 gk-panel gk-rounded gk-p-5");
  root.dataset.gpuiScope = scope;
  root.dataset.gpuiComponent = kind;
  root.setAttribute("aria-label", label);
  const header = part(root, "div", "heading", "gk-row gk-between gk-gap-2");
  part(header, "strong", "title", "gk-title", label);
  const output = part(header, "output", "value", "gk-scale-value");
  const handlers = new AbortController();
  const binding = connectControls(root);
  return {
    root, output, options: {signal:handlers.signal},
    refreshThumb:binding.refreshSubtree, trackRadioGroup:binding.trackRadioGroup,
    publish(state) {
      root.dataset.gpuiState = JSON.stringify(state);
      binding.refresh();
    },
    mount: {root, destroy() {
      handlers.abort();
      binding.destroy();
      root.remove();
    }}
  };
}
