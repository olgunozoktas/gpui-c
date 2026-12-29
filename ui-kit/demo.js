import { mountPanel } from "./kit.js";
import { loadGpuiWasmModule } from "../wasm/gpui-c.js";

const select = document.querySelector("#kit-scene");
const host = document.querySelector("#kit-demo");
const result = document.querySelector("#kit-state");
try {
  const runtime = await loadGpuiWasmModule({trustedSha256:{"scalar": "3331340ed29726af24bd942c3c88d739cfb54c65c2811865f0105f3c3c477d49", "simd128": "807367ec47d448df131f499862f64d6f8c6db8659ac3713f3256ce2f0ea0f367"},baseDir:"../wasm",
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

import { mountChoices } from "./choices.js";
mountChoices(gallery.querySelector("#choices"));
import { mountScales } from "./scales.js";
mountScales(gallery.querySelector("#scales"));
import { mountSteps } from "./steps.js";
mountSteps(gallery.querySelector("#steps"));

for (const example of gallery.querySelectorAll("[data-gpui-scope]")) {
  const target = "example-" + example.dataset.gpuiScope;
  if (!example.id) example.id = target;
  else example.firstElementChild.id = target;
  example.dataset.gpuiId ||= example.dataset.gpuiScope;
}
if (location.hash.startsWith("#example-")) document.getElementById(location.hash.slice(1))?.scrollIntoView();
