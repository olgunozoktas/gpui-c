/**
 * GPUI-C Documentation Interactive Controller (Strict CSP, DOM-safe APIs, Zero Node.js)
 */
import { loadGpuiWasmModule } from "../wasm/gpui-c.js";
import { connectControls } from "../ui-kit/agent.js";

const rootPrefix = document.body.dataset.root || "./";
const pageConfig = JSON.parse(document.body.dataset.pageConfig || "{}");

let canvasObserver;
let activeRuntime = null;
let activeInstance = null;
let forceScalar = new URLSearchParams(window.location.search).get("variant") === "scalar";

function setTheme(mode) {
  document.documentElement.setAttribute("data-theme", mode);
  const btn = document.getElementById("theme-toggle");
  if (btn) btn.textContent = mode === "dark" ? "Light" : "Dark";
  if (activeInstance) {
    const dark = document.getElementById("ctrl-dark");
    if (dark) {
      dark.checked = mode === "dark";
      dark.dispatchEvent(new Event("input"));
    } else activeInstance.setPropI32(1, mode === "dark" ? 1 : 0);
  }
}

async function initSearch() {
  const input = document.getElementById("site-search");
  const box = document.getElementById("search-results");
  if (!input || !box) return;
  let index = [];
  try {
    const file = document.getElementById("kit-gallery") ? "gallery-search.json" : "search-index.json";
    const resp = await fetch(`${rootPrefix}assets/${file}`, { credentials: "same-origin" });
    if (resp.ok) index = await resp.json();
  } catch {
    return;
  }

  function renderMatches(q) {
    const term = q.trim().toLowerCase();
    if (!term) {
      box.hidden = true;
      box.replaceChildren();
      return;
    }
    const hits = index
      .filter((item) => item.search.includes(term))
      .slice(0, 10);
    const frag = document.createDocumentFragment();
    if (hits.length === 0) {
      const empty = document.createElement("div");
      empty.className = "search-item";
      empty.textContent = "No matches";
      frag.appendChild(empty);
    } else {
      for (const h of hits) {
        const a = document.createElement("a");
        a.className = "search-item";
        a.href = `${rootPrefix}${h.route}`;
        a.textContent = h.name;
        const sm = document.createElement("small");
        sm.textContent = [h.category, h.symbols.join(", ")].filter(Boolean).join(" · ");
        a.appendChild(sm);
        frag.appendChild(a);
      }
    }
    box.replaceChildren(frag);
    box.hidden = false;
  }

  if (input.value) renderMatches(input.value);
  input.addEventListener("input", () => renderMatches(input.value));
  input.addEventListener("focus", () => renderMatches(input.value));
  input.parentElement.addEventListener("keydown", (event) => {
    if (event.key === "Escape" && !box.hidden) {
      input.focus();
      box.hidden = true;
    }
  });
  input.parentElement.addEventListener("focusout", event => {
    if (!input.parentElement.contains(event.relatedTarget)) box.hidden = true;
  });
  box.addEventListener("click", () => { box.hidden = true; });
  document.addEventListener("click", (ev) => {
    if (!box.contains(ev.target) && ev.target !== input) box.hidden = true;
  });
}

function wireCopyButtons() {
  for (const btn of document.querySelectorAll("[data-copy-target]")) {
    btn.addEventListener("click", async () => {
      const target = document.getElementById(btn.dataset.copyTarget);
      if (!target) return;
      try {
        await navigator.clipboard.writeText(target.textContent || "");
        const prev = btn.textContent;
        btn.textContent = "Copied!";
        setTimeout(() => { btn.textContent = prev; }, 1200);
      } catch {
        btn.textContent = "Copy blocked";
      }
    });
  }
}

function parseHashConfig() {
  const h = window.location.hash || "";
  if (!h.startsWith("#cfg=")) return {};
  try {
    const params = new URLSearchParams(h.slice(5));
    const out = {};
    for (const [k, v] of params.entries()) {
      const num = Number(v);
      if (Number.isFinite(num)) out[k] = num;
    }
    return out;
  } catch {
    return {};
  }
}

function writeHashConfig(values) {
  const params = new URLSearchParams();
  for (const [k, v] of Object.entries(values)) {
    params.set(k, String(v));
  }
  const hash = "#cfg=" + params.toString();
  history.replaceState(null, "", hash);
}

async function mountInteractiveDemo() {
  const canvas = document.getElementById("gpui-demo-canvas");
  if (!canvas) return;
  const statusEl = document.getElementById("demo-status");
  const telEl = document.getElementById("demo-telemetry");
  const errEl = document.getElementById("demo-error");
  const a11yNodesEl = document.getElementById("a11y-mirror-nodes");

  if (activeInstance) {
    activeInstance.destroy();
    activeInstance = null;
  }

  if (statusEl) statusEl.textContent = `Loading verified WASM (${forceScalar ? "Scalar" : "Auto SIMD128"})...`;
  if (errEl) { errEl.hidden = true; errEl.textContent = ""; }

  try {
    activeRuntime = await loadGpuiWasmModule({trustedSha256:{"scalar": "651b2d5182c64f5e9ebc1e905d28df006b355d6af51a6e02e7769fd3f4ec8ae7", "simd128": "495f10294221f54f84908f0a93866493e236a9b566b4bd5c5da63f4106b4f0e3"},
      baseDir: `${rootPrefix}wasm`,
      forceScalar
    });
  } catch (err) {
    if (errEl) {
      errEl.hidden = false;
      errEl.textContent = String(err);
    }
    if (statusEl) statusEl.textContent = "WASM verification or load failed";
    return;
  }

  const varBtn = document.getElementById("variant-toggle");
  if (varBtn) varBtn.textContent = activeRuntime.meta.hasSimd128 ? "SIMD128" : "Scalar";

  const selfRc = activeRuntime.exports.gpui_wasm_self_test();
  const initialScene = typeof pageConfig.scene_id === "number" ? pageConfig.scene_id : 0;

  canvasObserver?.disconnect();
  const fluid = initialScene >= 100;
  const fit = () => Math.max(280, Math.min(760, canvas.parentElement.clientWidth));
  const inspector = document.querySelector(".studio .inspector");
  canvas.dataset.captureWheel = [110,111].includes(initialScene) ? "1" : "0";
  let syncProps;
  const rangeFormat = initialScene === 110 ? new Intl.NumberFormat("en-US") : null;
  let lastRange = "";
  activeInstance = activeRuntime.mountCanvas(canvas, {
    width: fluid ? fit() : pageConfig.width || 760,
    height: pageConfig.height || 360,
    sceneId: initialScene,
    measureHash: !inspector || inspector.open,
    a11yRoot: a11yNodesEl,
    dialogOverlay: initialScene === 108,
    onFrame(t) {
      // Match the actual C hitboxes, including fractional bounds on resize.
      const tabs = initialScene === 106 ? a11yNodesEl?.firstElementChild : null;
      if (t.rendered && tabs?.getAttribute("role") === "tablist" && tabs._canvasWidth !== canvas.width) {
        tabs._canvasWidth = canvas.width;
        const ex = activeRuntime.exports;
        tabs.style.marginTop = ex.gpui_web_a11y_bound(t.handle, 0, 1) + "px";
        tabs.style.height = ex.gpui_web_a11y_bound(t.handle, 0, 3) + "px";
        for (let i = 0; i < tabs.children.length; ++i) {
          const bound = axis => ex.gpui_web_a11y_bound(t.handle, i, axis) + "px";
          Object.assign(tabs.children[i].style, {
            left:bound(0), top:bound(1), width:bound(2), height:bound(3)
          });
        }
      }
      if (t.rendered && initialScene === 107 && a11yNodesEl?.firstElementChild?.tagName === "H3") {
        const ex = activeRuntime.exports;
        const first = a11yNodesEl.firstElementChild;
        const expanded = ex.gpui_web_a11y_flags(t.handle, 0) & 8;
        if (first._width !== canvas.width) {
          first._width = canvas.width;
          a11yNodesEl.querySelectorAll("h3").forEach((heading, i) => {
            const bound = axis => ex.gpui_web_a11y_bound(t.handle, i, axis) + "px";
            Object.assign(heading.style, {left:bound(0), top:bound(1), width:bound(2), height:bound(3)});
          });
        } else if (first._expanded !== expanded) {
          // Only the second header moves when the first answer changes.
          const second = a11yNodesEl.querySelector("h3 ~ h3");
          if (second) second.style.top = ex.gpui_web_a11y_bound(t.handle, 1, 1) + "px";
        }
        first._expanded = expanded;
      }
      syncProps?.();
      const list = rangeFormat && a11yNodesEl?.firstElementChild;
      if (list && t.rendered) {
        const {firstRow, endRow, rowCount} = JSON.parse(list.dataset.gpuiState);
        const range = `${firstRow}-${endRow}`;
        if (range !== lastRange) {
          lastRange = range;
          list.dataset.range = `Rows ${rangeFormat.format(firstRow+1)}–${rangeFormat.format(endRow)} of ${rangeFormat.format(rowCount)}`;
        }
      }
      if (telEl && (!inspector || inspector.open)) {
        const gsapInfo = activeRuntime.meta.hasGsap
          ? ` | GSAP-C: ON (bindings=${activeRuntime.exports.gpui_web_gsap_live_bindings(t.handle)}, active=${activeRuntime.exports.gpui_web_gsap_active_tweens(t.handle)})`
          : " | GSAP-C: OFF (built-in spring)";
        telEl.textContent =
          `Variant: ${activeRuntime.meta.variant.toUpperCase()} (${(activeRuntime.meta.wasmBytes / 1024).toFixed(1)} KB)` +
          ` | Frame: ${t.frameMs.toFixed(2)} ms | Heap Allocs: ${t.allocs}` +
          ` | Idle Skips: ${t.idleSkips} | A11y Nodes: ${t.a11yCount}` +
          ` | Self-Test: ${selfRc === 0 ? "PASS" : "FAIL"}` +
          ` | FB Hash: 0x${t.fbHash.toString(16).padStart(8, "0")}${gsapInfo}`;
      }
    }
  });

  if (statusEl) {
    statusEl.textContent = `WebAssembly ready · ${activeRuntime.meta.variant.toUpperCase()}`;
  }

  if (inspector) inspector.ontoggle = () => {
    if (!activeInstance) return;
    activeInstance.measureHash = inspector.open;
    if (inspector.open) activeInstance.requestFrame();
  };
  if (fluid) {
    canvasObserver = new ResizeObserver(() => activeInstance?.resize(fit(), pageConfig.height));
    canvasObserver.observe(canvas.parentElement);
  }
  /* Apply URL hash config for non-sensitive typed controls */
  const hashCfg = parseHashConfig();
  const currentValues = {};
  const studio = canvas.closest(".studio");
  const binding = studio && connectControls(studio);
  const ctrlInputs = [...document.querySelectorAll("[data-prop-id]")];
  // Set bounds before the value when restoring a shared slider.
  ctrlInputs.sort((a,b) => Number(a.dataset.propKey === "value") - Number(b.dataset.propKey === "value"));

  for (const el of ctrlInputs) {
    const propId = Number(el.dataset.propId);
    const kind = el.dataset.propKind;
    const key = el.dataset.propKey;
    const valEl = document.getElementById(`val-${key}`);

    if (key in hashCfg) {
      if (el.type === "checkbox") el.checked = hashCfg[key] !== 0;
      else el.value = String(hashCfg[key]);
    }

    const applyValue = () => {
      const num = el.type === "checkbox" ? (el.checked ? 1 : 0) : Number(el.value);
      if (key === "min" || key === "max") {
        document.getElementById("ctrl-value")[key] = num;
      }
      currentValues[key] = num;
      if (valEl) valEl.textContent = String(num);
      if (kind === "f32") activeInstance.setPropF32(propId, num);
      else activeInstance.setPropI32(propId, num);
    };
    applyValue();
    if (key === "scroll" && rangeFormat && key in hashCfg) {
      // Recover the exact offset even when the range input or float32 rounds.
      const list = a11yNodesEl.firstElementChild;
      if (list) activeInstance.scrollBy(list.dataset.gpuiId, hashCfg[key] - activeInstance.getProp(key));
    }
    el.oninput = applyValue;
    el.onchange = applyValue;
  }

  syncProps = () => {
    for (const el of ctrlInputs) {
      const key = el.dataset.propKey;
      if (!["tab","expanded","undo_expanded","open","checked","on","value","scroll","val","dark"].includes(key)) continue;
      const id = Number(el.dataset.propId);
      const n = key === "scroll" && rangeFormat ? activeInstance.getProp(key) :
        el.dataset.propKind === "f32" ? Math.round(activeInstance.getPropF32(id)) : activeInstance.getPropI32(id);
      if (n === currentValues[key]) continue;
      currentValues[key] = n;
      if (el.type === "checkbox") el.checked = !!n;
      else el.value = String(n);
      const label = document.getElementById("val-" + key);
      if (label) label.textContent = String(n);
      // Only this typed input changed. Leave pending sibling mutations queued.
      binding?.refreshSubtree(el);
    }
  };
  for (const btn of document.querySelectorAll("[data-action-id]")) {
    btn.onclick = () => activeInstance.triggerAction(Number(btn.dataset.actionId));
  }

  const resetBtn = document.getElementById("btn-reset-demo");
  if (resetBtn) {
    resetBtn.onclick = () => {
      activeInstance.triggerAction(1);
      for (const el of ctrlInputs) {
        const defVal = el.dataset.defaultVal;
        if (el.type === "checkbox") el.checked = el.dataset.propKey === "dark" ? document.documentElement.dataset.theme === "dark" : defVal === "1";
        else el.value = defVal;
        el.dispatchEvent(new Event("input"));
      }
      history.replaceState(null, "", window.location.pathname + window.location.search);
    };
  }

  const shareBtn = document.getElementById("btn-share-demo");
  if (shareBtn) {
    shareBtn.onclick = () => {
      writeHashConfig(currentValues);
      shareBtn.textContent = "URL Updated!";
      setTimeout(() => { shareBtn.textContent = "Share Config"; }, 1200);
    };
  }

  /* 6-scene switcher on Showcase page */
  const sceneTabs = document.querySelectorAll("[data-scene-tab]");
  for (const tab of sceneTabs) {
    tab.addEventListener("click", () => {
      for (const t of sceneTabs) t.classList.remove("active");
      tab.classList.add("active");
      activeInstance.selectScene(Number(tab.dataset.sceneTab));
    });
  }

  /* Parity trace button */
  const parityBtn = document.getElementById("btn-run-parity");
  const parityOut = document.getElementById("parity-output");
  if (parityBtn && parityOut) {
    parityBtn.addEventListener("click", () => {
      const rc = activeRuntime.exports.gpui_web_run_parity_trace(activeInstance.handle);
      const len = activeRuntime.exports.gpui_web_parity_trace_len(activeInstance.handle);
      const lastW = len > 0 ? activeRuntime.exports.gpui_web_parity_sidebar_w(activeInstance.handle, len - 1) : 0;
      const lastB0 = len > 0 ? activeRuntime.exports.gpui_web_parity_bar0(activeInstance.handle, len - 1) : 0;
      const hash = (activeRuntime.exports.gpui_web_parity_fb_hash_lo(activeInstance.handle) >>> 0).toString(16).padStart(8, "0");
      parityOut.textContent =
        `Parity 40-frame trace rc=${rc} | samples=${len} | final sidebar_w=${lastW.toFixed(4)} | final bar0=${lastB0.toFixed(4)} | fb_hash=0x${hash}`;
      activeInstance.stepNow(performance.now());
    });
  }

  /* Performance Lab live benchmarks */
  const benchBtn = document.getElementById("btn-run-benchmarks");
  const benchOut = document.getElementById("bench-output");
  if (benchBtn && benchOut) {
    benchBtn.addEventListener("click", () => {
      const ex = activeRuntime.exports;
      const scBlend = ex.gpui_wasm_bench_blend_us(518400, 0);
      const simdBlend = ex.gpui_wasm_bench_blend_us(518400, 1);
      const layUs = ex.gpui_wasm_bench_layout_us(50, 20);
      const vlUs = ex.gpui_wasm_bench_vlist_us(200000);
      if (![scBlend, simdBlend, layUs, vlUs].every(t => Number.isFinite(t) && t > 0)) {
        benchOut.textContent = "A benchmark failed or ran below clock resolution. Try again.";
        return;
      }
      const handle = ex.gpui_web_create(640, 360, 1);
      if (!handle) {
        benchOut.textContent = "Could not create a separate dashboard for the trace.";
        return;
      }
      try {
        const start = performance.now();
        const rc = ex.gpui_web_run_parity_trace(handle);
        const elapsed = performance.now() - start;
        if (rc !== 0 || ex.gpui_web_parity_trace_len(handle) !== 40) {
          benchOut.textContent = "Dashboard trace failed. No timing recorded.";
          return;
        }
        const hash = (ex.gpui_web_parity_fb_hash_lo(handle) >>> 0).toString(16).padStart(8, "0");
        benchOut.textContent =
          `Device-local WASM observation (${activeRuntime.meta.variant.toUpperCase()}):
` +
          `  Alpha Blend 518,400 px Scalar : ${scBlend.toFixed(1)} us
` +
          `  Alpha Blend 518,400 px Active : ${simdBlend.toFixed(1)} us (${(scBlend / simdBlend).toFixed(2)}x)
` +
          `  SoA Layout 1,051 nodes        : ${layUs.toFixed(1)} us
` +
          `  Fenwick VirtualList 200K seek : ${vlUs.toFixed(2)} us
` +
          `  Dashboard 40 frames, one run  : ${elapsed.toFixed(2)} ms · hash ${hash}`;
      } finally {
        ex.gpui_web_destroy(handle);
      }
    });
  }

  /* Expose clean test hook for automated Node-free browser verification */
  window.__gpuiDocs = {
    runtime: activeRuntime,
    instance: activeInstance,
    pageConfig
  };
}

document.addEventListener("DOMContentLoaded", () => {
  function revealBenchmark() {
    const target = document.getElementById(location.hash.slice(1));
    const group = target?.closest("details.kit-benchmarks");
    if (group) {
      group.open = true;
      target.scrollIntoView();
    }
  }
  revealBenchmark();
  window.addEventListener("hashchange", revealBenchmark);
  const menuBtn = document.getElementById("menu-toggle");
  const sidebar = document.getElementById("sidebar");
  if (menuBtn && sidebar) {
    connectControls(sidebar);
    const current = sidebar.querySelector('a[aria-current="page"]');
    if (current && sidebar.offsetWidth && !menuBtn.offsetWidth) {
      const bottom = current.getBoundingClientRect().bottom - sidebar.getBoundingClientRect().bottom;
      if (bottom > 0) sidebar.scrollTop += bottom + 16;
    }
    function setMenu(open) {
      sidebar.classList.toggle("open", open);
      menuBtn.setAttribute("aria-expanded", String(open));
      if (open) {
        const group = current?.closest("details");
        if (group) group.open = true;
        (current || sidebar.querySelector("a"))?.focus();
      }
    }
    menuBtn.addEventListener("click", () => setMenu(!sidebar.classList.contains("open")));
    sidebar.addEventListener("click", event => {
      if (event.target.closest("a")) setMenu(false);
    });
    document.addEventListener("keydown", event => {
      if (event.key === "Escape" && sidebar.classList.contains("open")) {
        setMenu(false);
        menuBtn.focus();
      }
    });
    document.addEventListener("focusin", event => {
      if (sidebar.classList.contains("open") && event.target !== menuBtn &&
          !sidebar.contains(event.target)) setMenu(false);
    });
  }
  const themeBtn = document.getElementById("theme-toggle");
  if (themeBtn) {
    themeBtn.addEventListener("click", () => {
      const cur = document.documentElement.getAttribute("data-theme") || "dark";
      setTheme(cur === "dark" ? "light" : "dark");
    });
  }
  const varBtn = document.getElementById("variant-toggle");
  if (varBtn) {
    varBtn.addEventListener("click", () => {
      forceScalar = !forceScalar;
      if (document.getElementById("kit-demo")) {
        const url = new URL(location.href);
        url.searchParams.set("variant", forceScalar ? "scalar" : "auto");
        location.assign(url);
        return;
      }
      mountInteractiveDemo();
    });
  }

  const split = document.getElementById("compare-position");
  if (split) {
    const stage = split.closest("figure").querySelector(".compare-stage");
    const update = () => {
      const value = split.valueAsNumber;
      stage.style.setProperty("--split", value + "%");
      stage.toggleAttribute("data-edge", value === 0 || value === 100);
      split.setAttribute("aria-valuetext", value + "% C, " + (100 - value) + "% RS");
      split.dataset.gpuiState = JSON.stringify({value, disabled:split.disabled});
    };
    const drag = event => {
      const rect = stage.getBoundingClientRect();
      const before = split.value;
      split.valueAsNumber = Math.round(100 * (event.clientX - rect.left) / rect.width);
      if (before !== split.value) split.dispatchEvent(new Event("input", {bubbles:true}));
    };
    stage.addEventListener("pointerdown", event => {
      if (!event.isPrimary || event.button !== 0 || split.disabled) return;
      event.preventDefault();
      stage.setPointerCapture(event.pointerId);
      split.focus({preventScroll:true});
      drag(event);
    });
    stage.addEventListener("pointermove", event => {
      if (event.isPrimary && stage.hasPointerCapture(event.pointerId)) drag(event);
    });
    stage.addEventListener("pointerup", event => {
      if (!event.isPrimary || !stage.hasPointerCapture(event.pointerId)) return;
      drag(event);
      split.dispatchEvent(new Event("change", {bubbles:true}));
    });
    split.addEventListener("input", update);
    update();
  }
  initSearch();
  wireCopyButtons();
  mountInteractiveDemo();
});

window.addEventListener("pagehide", () => {
  if (activeInstance) {
    activeInstance.destroy();
    activeInstance = null;
  }
});
