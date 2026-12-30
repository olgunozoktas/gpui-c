// Local-only measurements. Keep one bounded series per loaded WASM module.
import {connectControls} from "../ui-kit/modules/agent.js?v=77c2a9074bcdbf2d1fadafaa";

const limit = 12;
const metrics = [
  ["scalar_us", "Scalar blend", "µs", 1],
  ["active_us", "Active blend", "µs", 1],
  ["layout_us", "Layout", "µs", 2],
  ["seek_us", "List seek", "µs", 3],
  ["dashboard_ms", "40 frames", "ms", 2]
];

function measure(ex, activeFirst) {
  const blend = flag => ex.gpui_wasm_bench_blend_us(518400, flag);
  const first = blend(+activeFirst);
  const second = blend(+!activeFirst);
  const sample = {
    activeFirst,
    scalar_us: activeFirst ? second : first,
    active_us: activeFirst ? first : second,
    layout_us: ex.gpui_wasm_bench_layout_us(50, 20),
    seek_us: ex.gpui_wasm_bench_vlist_us(200000)
  };
  const handle = ex.gpui_web_create(640, 360, 1);
  if (!handle) throw Error("Could not create a dashboard");
  try {
    const start = performance.now();
    const rc = ex.gpui_web_run_parity_trace(handle);
    sample.dashboard_ms = performance.now() - start;
    if (rc !== 0 || ex.gpui_web_parity_trace_len(handle) !== 40) {
      throw Error("Incomplete dashboard trace");
    }
    sample.hash = (ex.gpui_web_parity_fb_hash_lo(handle) >>> 0).toString(16).padStart(8, "0");
  } finally {
    ex.gpui_web_destroy(handle);
  }
  for (const [key, label] of metrics) {
    if (!Number.isFinite(sample[key]) || sample[key] <= 0) {
      throw Error(label + " failed or ran below clock resolution");
    }
  }
  return sample;
}

function summarize(samples) {
  const summary = {};
  for (const [key] of metrics) {
    const sorted = samples.map(sample => sample[key]).sort((a, b) => a - b);
    const mid = Math.floor(sorted.length / 2);
    const median = sorted.length % 2 ? sorted[mid] : (sorted[mid - 1] + sorted[mid]) / 2;
    summary[key] = {median, min:sorted[0], max:sorted.at(-1)};
  }
  return summary;
}

// Normalize first so the largest positive measurement always fills the bar.
function barWidth(value, maximum) {
  return (value / maximum) * 100 + "%";
}

function display(samples, variant, rejected) {
  const summary = summarize(samples);
  const latest = samples.at(-1);
  const rows = metrics.map(([key, label, unit, precision]) => {
    const {median, min, max} = summary[key];
    const fmt = n => n.toFixed(precision);
    const tr = document.createElement("tr");
    const th = document.createElement("th");
    th.scope = "row";
    th.textContent = label + " (" + unit + ")";
    tr.appendChild(th);
    for (const value of [fmt(latest[key]), fmt(median), fmt(min) + " – " + fmt(max)]) {
      const td = document.createElement("td");
      td.textContent = value;
      tr.appendChild(td);
    }
    return tr;
  });
  document.querySelector("#bench-series tbody").replaceChildren(...rows);
  const values = [summary.scalar_us.median, summary.active_us.median];
  document.querySelectorAll("#local-blend .plot-row").forEach((row, i) => {
    row.querySelector("rect").setAttribute("width", barWidth(values[i], Math.max(...values)));
    row.lastElementChild.textContent = values[i].toFixed(1) + " µs";
  });
  document.getElementById("bench-variant").textContent =
    variant === "simd128" ? "SIMD128" : "Scalar B";
  document.getElementById("bench-count").textContent =
    samples.length + (samples.length === 1 ? " run" : " runs") + " · " + variant.toUpperCase() +
    (rejected ? " · " + rejected + " excluded since reset" : "");
  document.getElementById("bench-series").hidden = false;
  return "Dashboard 40 frames · median " + summary.dashboard_ms.median.toFixed(2) +
    " ms · hash " + latest.hash;
}

document.addEventListener("gpui-benchmark-ready", ({detail:runtime}) => {
  const run = document.getElementById("btn-run-benchmarks");
  const clear = document.getElementById("bench-clear");
  const save = document.getElementById("bench-download");
  const output = document.getElementById("bench-output");
  const variant = runtime.meta.variant;
  const samples = [];
  let accepted = 0;
  let rejected = 0;
  connectControls(run.closest(".demo-toolbar"));
  run.disabled = false;
  run.addEventListener("click", () => {
    let sample;
    try {
      sample = measure(runtime.exports, accepted % 2 === 1);
      if (samples.length && samples[0].hash !== sample.hash) throw Error("Final frame hash changed");
    } catch (error) {
      rejected++;
      if (samples.length) display(samples, variant, rejected);
      output.textContent = error.message + ". Run excluded. Try again or clear the series.";
      clear.disabled = false;
      return;
    }
    accepted++;
    if (samples.length === limit) samples.shift();
    samples.push(sample);
    output.textContent = display(samples, variant, rejected);
    clear.disabled = save.disabled = false;
  });
  clear.addEventListener("click", () => {
    accepted = rejected = samples.length = 0;
    document.getElementById("bench-series").hidden = true;
    document.querySelector("#bench-series tbody").replaceChildren();
    output.textContent = "Results cleared. Run again to start a new series.";
    run.focus();
    clear.disabled = save.disabled = true;
  });
  save.addEventListener("click", () => {
    const report = {
      schema:1, variant, wasmBytes:runtime.meta.wasmBytes,
      wasmSha256:runtime.meta.manifest?.[variant]?.sha256 ?? null,
      workload:{blendPixels:518400, layoutNodes:1051, listRows:200000, seeksPerPass:4000, seekPasses:64, dashboardFrames:40},
      limit, accepted, rejected, samples, summary:summarize(samples)
    };
    download(report, "gpui-c-" + variant + ".json");
  });
}, {once:true});

function download(report, filename) {
  const blob = new Blob([JSON.stringify(report, null, 2)], {type:"application/json"});
  const link = document.createElement("a");
  link.download = filename;
  link.href = URL.createObjectURL(blob);
  link.click();
  setTimeout(() => URL.revokeObjectURL(link.href), 1000);
}

function setupPairs() {
  const run = document.getElementById("pair-run");
  const save = document.getElementById("pair-save");
  const clear = document.getElementById("pair-clear");
  const status = document.getElementById("pair-output");
  const result = document.getElementById("pair-result");
  const manual = document.getElementById("btn-run-benchmarks");
  let worker = null;
  let report = null;
  connectControls(run.closest(".bench-actions"));
  function finish(message) {
    worker?.terminate();
    worker = null;
    manual.disabled = false;
    run.textContent = "Compare builds";
    status.textContent = message;
    result.hidden = save.disabled = clear.disabled = !report;
  }
  function show(data) {
    const rows = [data.summary.scalar_ms, data.summary.simd128_ms];
    const longest = Math.max(...rows.map(row => row.median));
    result.querySelectorAll(".plot-row").forEach((row, i) => {
      const {median, min, max} = rows[i];
      row.querySelector("rect").setAttribute("width", barWidth(median, longest));
      row.lastElementChild.textContent = median.toFixed(2) + " ms";
      result.querySelectorAll(".pair-range")[i].textContent =
        "Range " + min.toFixed(2) + " – " + max.toFixed(2) + " ms";
    });
    result.querySelector("strong").textContent =
      (rows[0].median / rows[1].median).toFixed(2) + "× scalar / SIMD128";
    report = data;
    finish("4 pairs · 120 trace values matched per run · final hash " + data.hash);
  }
  run.addEventListener("click", () => {
    if (worker) return finish("Comparison cancelled. No partial results retained.");
    report = null;
    result.hidden = save.disabled = clear.disabled = manual.disabled = true;
    run.textContent = "Cancel comparison";
    status.textContent = "Checking both builds and warming up…";
    try {
      const current = new Worker(new URL("./pairs.js?v=e2137f34734c4274fbfc2956", import.meta.url), {type:"module"});
      worker = current;
      current.onmessage = ({data}) => {
        if (worker !== current) return;
        if (data.error) finish(data.error + ". No comparison saved.");
        else if (data.report) show(data.report);
        else status.textContent = "Measuring pair " + (data.completed + 1) + " of 4…";
      };
      current.onerror = () => {
        if (worker === current) finish("Worker failed. Check module support and reload.");
      };
    } catch {
      finish("This browser could not start a module worker.");
    }
  });
  window.addEventListener("pagehide", () => {
    if (worker) finish("Comparison cancelled during navigation.");
  });
  clear.addEventListener("click", () => {
    report = null;
    finish("Comparison cleared.");
    run.focus();
  });
  save.addEventListener("click", () => {
    if (report) download(report, "gpui-c-dashboard-pairs.json");
  });
  run.disabled = false;
}

document.addEventListener("gpui-benchmark-ready", setupPairs, {once:true});
