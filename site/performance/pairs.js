// A fresh, short-lived worker owns both modules. Never post partial measurements.
import {detectWasmSimd128, loadGpuiWasmModule} from "../wasm/gpui-c.js?v=5b0295f42f76936a2e9251cb";

function trace(ex) {
  const handle = ex.gpui_web_create(640, 360, 1);
  if (!handle) throw Error("Dashboard allocation failed");
  try {
    const start = performance.now();
    const rc = ex.gpui_web_run_parity_trace(handle);
    const ms = performance.now() - start;
    if (rc !== 0 || ex.gpui_web_parity_trace_len(handle) !== 40) throw Error("Incomplete dashboard trace");
    if (!Number.isFinite(ms) || ms <= 0) throw Error("Invalid timer interval");
    const values = [];
    for (let i = 0; i < 40; i++) {
      values.push(ex.gpui_web_parity_sidebar_w(handle, i), ex.gpui_web_parity_dialog_op(handle, i),
                  ex.gpui_web_parity_bar0(handle, i));
    }
    if (!values.every(Number.isFinite)) throw Error("Non-finite dashboard output");
    const hash = (ex.gpui_web_parity_fb_hash_lo(handle) >>> 0).toString(16).padStart(8, "0");
    return {ms, values, hash};
  } finally {
    ex.gpui_web_destroy(handle);
  }
}

async function compare() {
  if (!detectWasmSimd128()) throw Error("This browser does not support SIMD128");
  const modules = {};
  const sha256 = {};
  for (const variant of ["scalar", "simd128"]) {
    const runtime = await loadGpuiWasmModule({trustedSha256:{"scalar": "05c0b67d6a029ed58ba1e08333653f6b5d9161c57c8ee68681e6e7f1219931b8", "simd128": "d107285b450addafe97d8c85b07b1e2df24b53e9f0ae8a70e5c4e2c4bd3ee71f"},baseDir:"../wasm", forceScalar:variant === "scalar"});
    const {meta, exports} = runtime;
    if (meta.variant !== variant || meta.hasSimd128 !== (variant === "simd128") ||
        exports.gpui_wasm_self_test() !== 0) throw Error("Module self-test or variant check failed");
    modules[variant] = runtime;
    sha256[variant] = meta.manifest[variant].sha256;
  }
  const gsap = modules.scalar.meta.hasGsap;
  if (gsap !== modules.simd128.meta.hasGsap) throw Error("GSAP profiles differ");
  const samples = [];
  let reference;
  for (let i = -1; i < 4; i++) {
    const order = i % 2 ? ["simd128", "scalar"] : ["scalar", "simd128"];
    const sample = {first:order[0]};
    for (const variant of order) {
      const result = trace(modules[variant].exports);
      reference ??= result;
      if (result.hash !== reference.hash || result.values.some((v, j) => v !== reference.values[j])) {
        throw Error("Dashboard outputs differ");
      }
      sample[variant + "_ms"] = result.ms;
    }
    if (i >= 0) samples.push(sample);
    if (i < 3) postMessage({completed:samples.length});
  }
  const summary = {};
  for (const key of ["scalar_ms", "simd128_ms"]) {
    const times = samples.map(row => row[key]).sort((a, b) => a - b);
    summary[key] = {min:times[0], median:(times[1] + times[2]) / 2, max:times[3]};
  }
  return {schema:1, workload:"dashboard", frames:40, warmupPairs:1, gsap, sha256,
          hash:reference.hash, traceColumns:["sidebarWidth", "dialogOpacity", "firstBarHeight"],
          trace:reference.values, samples, summary};
}

compare().then(report => postMessage({report}), error => postMessage({error:error.message}));
