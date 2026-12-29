import { mountPanel } from "./kit.js";

const select = document.querySelector("#kit-scene");
const host = document.querySelector("#kit-demo");
const result = document.querySelector("#kit-state");
async function mountWasm() {
  try {
    const {loadGpuiWasmModule} = await import("../wasm/gpui-c.js");
    const runtime = await loadGpuiWasmModule({trustedSha256:{"scalar": "0933f4e4d2a1ef00a8a52892f2a09a857c67df16ae352fe60093a55e5cc61812", "simd128": "bfac583362a723858ce3003fcc2a6f8e453459eb781cd2f1754b0431ca8190ed"},baseDir:"../wasm",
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
}
void mountWasm();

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

import { mountDateRangePicker } from "./period.js";
mountDateRangePicker(gallery.querySelector("#period"), {
  month:"2024-02", value:{start:"2024-02-12", end:"2024-02-16"}
});
import { mountButtons } from "./shell.js";
import { mountAccount } from "./account.js";
mountButtons(gallery.querySelector("#buttons"));
const account = mountAccount(gallery.querySelector("#account"));
function routeAccount() {
  if (["#example-login", "#example-forgot-password"].includes(location.hash)) {
    account.setMode(location.hash.slice(9));
    account.root.scrollIntoView();
  }
}
window.addEventListener("hashchange", routeAccount);
gallery.ownerDocument.querySelector(".kit-jumps").addEventListener("click", e => {
  if (e.target.hash === location.hash) routeAccount();
});

for (const example of gallery.querySelectorAll("[data-gpui-scope]")) {
  if (example.closest("#account") && example !== account.root) continue;
  const target = "example-" + example.dataset.gpuiScope;
  if (!example.id) example.id = target;
  else example.firstElementChild.id = target;
  example.dataset.gpuiId ||= example.dataset.gpuiScope;
}
routeAccount();
if (location.hash.startsWith("#example-")) document.getElementById(location.hash.slice(1))?.scrollIntoView();
