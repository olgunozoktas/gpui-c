import { mountPanel } from "./kit.js";
import { loadGpuiWasmModule } from "../wasm/gpui-c.js";

const select = document.querySelector("#kit-scene");
const host = document.querySelector("#kit-demo");
const result = document.querySelector("#kit-state");
try {
  const runtime = await loadGpuiWasmModule({trustedSha256:{"scalar": "b37e09081eacce9ab889d8fb627e4e3cd4a26d94810822fe2da3d5e7fb6f998b", "simd128": "0f2bf696267e37f6ed550105a2f5f60ab18cda2db6a0d80d04e166bee4ff628d"},baseDir:"../wasm",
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
