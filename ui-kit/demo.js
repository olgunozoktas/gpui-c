import { mountPanel } from "./kit.js";
import { loadGpuiWasmModule } from "../wasm/gpui-c.js";

const select = document.querySelector("#kit-scene");
const host = document.querySelector("#kit-demo");
const result = document.querySelector("#kit-state");
try {
  const runtime = await loadGpuiWasmModule({trustedSha256:{"scalar": "2a5b2d50b463a22b89548a7839514529c8df1938c15249ee918d70410a6c6362", "simd128": "7f538039383159ebfeb99fb3d209d602a55fa568062c413bb0c7ccd14ef65ccd"},baseDir:"../wasm",
    forceScalar:new URLSearchParams(location.search).get("variant") === "scalar"});
  document.querySelector("#variant-toggle").textContent = runtime.meta.hasSimd128 ? "SIMD128" : "Scalar";
  let panel;
  const update = () => {
    const {id, sceneId, state} = panel.instance.describe();
    result.textContent = JSON.stringify({id, sceneId, state}, null, 2);
  };
  const observer = new MutationObserver(update);
  function render() {
    observer.disconnect();
    panel?.destroy();
    panel = mountPanel(host, runtime, Number(select.value), {dark:document.documentElement.dataset.theme === "dark"});
    observer.observe(host.querySelector("canvas"), {attributes:true, attributeFilter:["data-gpui-state"]});
    update();
  }
  select.onchange = render;
  render();
  new MutationObserver(() => {
    panel.instance.setPropI32(1, Number(document.documentElement.dataset.theme === "dark"));
    host.firstElementChild.dataset.mode = document.documentElement.dataset.theme;
  }).observe(document.documentElement, {attributes:true, attributeFilter:["data-theme"]});
} catch (error) {
  result.textContent = String(error);
}

import { mountFields } from "./fields.js";
import { mountNavigation } from "./navigation.js";
const gallery = document.querySelector("#kit-gallery");
const theme = () => { gallery.dataset.mode = document.documentElement.dataset.theme; };
theme();
new MutationObserver(theme).observe(document.documentElement, {attributes:true, attributeFilter:["data-theme"]});
mountFields(gallery.querySelector("#fields"));
mountNavigation(gallery.querySelector("#navigation"));
import {mountWorkspace} from "./workspace.js";
mountWorkspace(gallery.querySelector("#workspace"));
import {mountOverlays} from "./overlays.js";
mountOverlays(gallery.querySelector("#overlays"));
import {mountDocuments} from "./documents.js";
mountDocuments(gallery.querySelector("#documents"));
import {mountMedia} from "./media.js";
mountMedia(gallery.querySelector("#media"));

for (const example of gallery.querySelectorAll("[data-gpui-scope]")) {
  const target = "example-" + example.dataset.gpuiScope;
  if (!example.id) example.id = target;
  else example.firstElementChild.id = target;
  example.dataset.gpuiId ||= example.dataset.gpuiScope;
}
if (location.hash.startsWith("#example-")) document.getElementById(location.hash.slice(1))?.scrollIntoView();
