import { mountPanel } from "./kit.js";
import { loadGpuiWasmModule } from "../wasm/gpui-c.js";

const select = document.querySelector("#kit-scene");
const host = document.querySelector("#kit-demo");
const result = document.querySelector("#kit-state");
try {
  const runtime = await loadGpuiWasmModule({baseDir:"../wasm",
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
