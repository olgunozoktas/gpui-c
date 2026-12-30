/**
 * GPUI-C Documentation Interactive Controller (Strict CSP, DOM-safe APIs, Zero Node.js)
 */
import { connectControls } from "../ui-kit/modules/agent.js?v=77c2a9074bcdbf2d1fadafaa";

const rootPrefix = document.body.dataset.root || "./";
const pageConfig = JSON.parse(document.body.dataset.pageConfig || "{}");

let canvasObserver;
let activeRuntime = null;
let activeInstance = null;
let forceScalar = new URLSearchParams(window.location.search).get("variant") === "scalar";

window.addEventListener("gpui-theme", () => {
  const mode = document.documentElement.dataset.theme;
  if (activeInstance) {
    const dark = document.getElementById("ctrl-dark");
    if (dark) {
      dark.checked = mode === "dark";
      dark.dispatchEvent(new Event("input"));
    } else activeInstance.setPropI32(1, mode === "dark" ? 1 : 0);
  }
});

function initSearch() {
  const input = document.getElementById("site-search");
  const box = document.getElementById("search-results");
  const status = document.getElementById("search-status");
  if (!input || !box || !status) return;
  const host = input.parentElement;
  const results = connectControls(box);
  // Setting scrollTop after replacing rows can force synchronous layout.
  // Reset only after actual scrolling, including keyboard focus movement.
  let scrolled = false;
  box.addEventListener("scroll", () => { scrolled = box.scrollTop !== 0; });
  const normalize = text => text.trim().toLowerCase().replace(/[-_ ]+/g, " ");
  let index;
  let loading = false;
  let dismissed = false;

  // The native searchbox controls a list of real links. Keep disclosure
  // metadata on the input without replacing its role or exposing the query.
  function publish(expanded, text) {
    if (expanded === box.hidden) box.hidden = !expanded;
    if (status.textContent !== text) status.textContent = text;
    const state = JSON.stringify({disabled:input.disabled, filled:!!input.value, expanded});
    if (input.dataset.gpuiState !== state) input.dataset.gpuiState = state;
  }

  function hide() {
    if (box.firstChild) box.replaceChildren();
    publish(false, "");
  }

  function message(text) {
    if (box.firstChild?.textContent !== text || box.firstChild?.tagName !== "DIV") {
      const row = document.createElement("div");
      row.className = "search-item";
      row.textContent = text;
      box.replaceChildren(row);
    }
    publish(true, text);
  }

  function link(item) {
    if (item.link) return item.link;
    const a = document.createElement("a");
    a.className = "search-item";
    a.dataset.gpuiId = "search-hit-" + encodeURIComponent(item.id);
    a.href = rootPrefix + item.route;
    a.textContent = item.name;
    const sm = document.createElement("small");
    sm.textContent = [item.category, item.symbols.join(", ")].filter(Boolean).join(" · ");
    a.appendChild(sm);
    // A retained reference to a removed result must not activate it.
    a.addEventListener("click", event => {
      if (!a.isConnected || a.parentElement !== box || box.hidden) event.preventDefault();
    });
    item.link = a;
    return a;
  }

  function render() {
    const term = normalize(input.value);
    if (!term || dismissed || input.disabled) {
      hide();
      return;
    }
    if (!index) {
      message("Loading results…");
      load();
      return;
    }
    // Stable ordering within each rank. Only materialize visible links.
    const ranks = [[], [], [], [], []];
    for (const item of index) {
      const rank = item.title === term ? 0 :
        item.keys.includes(term) ? 1 :
        item.title.startsWith(term) ? 2 :
        item.title.includes(term) ? 3 :
        item.words.includes(term) ? 4 : -1;
      if (rank >= 0 && ranks[rank].length < 10) ranks[rank].push(item);
    }
    const hits = ranks.flat().slice(0, 10);
    if (!hits.length) return message("No matches");
    if (hits.length !== box.childElementCount ||
        hits.some((item, i) => item.link !== box.children[i])) {
      box.replaceChildren(...hits.map(link));
      // A caller may inspect a hit before the next observer delivery.
      results.refresh();
      if (scrolled) {
        box.scrollTop = 0;
        scrolled = false;
      }
    }
    publish(true, hits.length + (hits.length === 1 ? " result" : " results") +
      " shown. Use the arrow keys to navigate.");
  }

  async function load() {
    if (loading || index) return;
    loading = true;
    try {
      const file = document.getElementById("kit-gallery") ? "gallery-search.json" : "search-index.json";
      const resp = await fetch(rootPrefix + "assets/" + file, {credentials:"same-origin"});
      if (!resp.ok) throw Error("Search index unavailable");
      const rows = await resp.json();
      index = rows.map(item => ({
        ...item, title:normalize(item.name), words:normalize(item.search),
        keys:[normalize(item.id), ...item.symbols.filter(s => s.startsWith("gpui_") || s.startsWith("GPUI_")).map(normalize)]
      }));
      if (document.activeElement === input) render();
    } catch {
      if (!dismissed && document.activeElement === input && input.value.trim()) {
        message("Search unavailable. Edit your search to retry.");
      }
    } finally {
      loading = false;
    }
  }

  hide();
  new MutationObserver(() => {
    if (input.disabled) hide();
    else publish(!box.hidden, status.textContent);
  }).observe(input, {attributes:true, attributeFilter:["disabled"]});
  input.addEventListener("input", () => { dismissed = false; render(); });
  input.addEventListener("click", () => {
    if (box.hidden && input.value.trim()) { dismissed = false; render(); }
  });
  input.addEventListener("focus", event => {
    if (box.contains(event.relatedTarget)) return;
    dismissed = false;
    load();
    if (input.value) render();
  });
  if (document.activeElement === input) load();
  host.addEventListener("keydown", event => {
    if (event.defaultPrevented || event.isComposing || event.altKey || event.ctrlKey || event.metaKey || event.shiftKey) return;
    if (event.key === "Escape" && !box.hidden) {
      event.preventDefault();
      dismissed = true;
      input.focus();
      hide();
      return;
    }
    if (box.contains(event.target) && (event.key === "Home" || event.key === "End")) {
      event.preventDefault();
      (event.key === "Home" ? box.firstElementChild : box.lastElementChild)?.focus();
      return;
    }
    if (event.key === "ArrowDown" || event.key === "ArrowUp") {
      if (box.hidden && input.value.trim()) { dismissed = false; render(); }
      const first = box.querySelector("a");
      if (!first) return;
      event.preventDefault();
      const next = event.key === "ArrowDown"
        ? (event.target === input ? first : event.target.nextElementSibling)
        : (event.target === input ? box.lastElementChild : event.target.previousElementSibling);
      (next || input).focus();
    } else if (event.key === "Enter" && event.target === input && !box.hidden) {
      event.preventDefault();
      const first = box.querySelector("a");
      if (first) first.click();
      else if (loading) message("Loading results… Press Enter when results appear.");
    }
  });
  host.addEventListener("focusout", event => {
    if (!host.contains(event.relatedTarget)) hide();
  });
  box.addEventListener("click", event => {
    if (event.target.closest("a")) hide();
  });
  document.addEventListener("click", event => {
    if (!box.hidden && !host.contains(event.target)) hide();
  });
}

function wireCopyButtons() {
  for (const btn of document.querySelectorAll("[data-copy-target]")) {
    if (btn.closest(".native-guide")) {
      btn.dataset.gpuiId = "copy-" + btn.dataset.copyTarget;
      connectControls(btn);
    }
    const idle = btn.textContent;
    const status = document.getElementById(btn.dataset.copyTarget + "-feedback");
    let generation = 0, reset;
    btn.addEventListener("click", async () => {
      const target = document.getElementById(btn.dataset.copyTarget);
      if (!target) return;
      const request = ++generation;
      clearTimeout(reset);
      btn.textContent = idle;
      if (status) status.textContent = "";
      let result;
      try {
        await navigator.clipboard.writeText(target.textContent || "");
        result = "Copied!";
      } catch {
        result = "Copy blocked";
      }
      if (generation !== request) return;
      btn.textContent = result;
      if (status) status.textContent = result;
      reset = setTimeout(() => {
        btn.textContent = idle;
        if (status) status.textContent = "";
      }, 1200);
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

async function loadDemoRuntime(forceScalar) {
  const { loadGpuiWasmModule } = await import("../wasm/gpui-c.js?v=5b0295f42f76936a2e9251cb");
  return await loadGpuiWasmModule({trustedSha256:{"scalar": "a98c94f21ec56a24dbf119e91ed479beca753a5d7f151662dc2e26bd3e86e171", "simd128": "5adf42a41ba9aed2256be6add66b7d62278d9308dba9af26e2c8933331e343f0"},baseDir: `${rootPrefix}wasm`, forceScalar});
}

function loadLabControls() {
  const template = document.getElementById("lab-controls");
  if (!template) return;
  return new Promise((resolve, reject) => {
    // Import the versioned, integrity-pinned module only when the lab opens.
    const script = document.importNode(template.content.firstElementChild, true);
    script.onload = resolve;
    script.onerror = () => reject(Error("Benchmark controls failed to load. Reload to retry."));
    document.head.append(script);
  });
}

async function mountInteractiveDemo() {
  const canvas = document.getElementById("gpui-demo-canvas");
  if (!canvas) return;
  const statusEl = document.getElementById("demo-status");
  const telEl = document.getElementById("demo-telemetry");
  const errEl = document.getElementById("demo-error");
  const a11yNodesEl = document.getElementById("a11y-mirror-nodes");
  const remount = !!activeInstance;
  const switcher = document.getElementById("scene-tabs");
  function notify(detail) {
    if (switcher) canvas.dispatchEvent(new CustomEvent("gpui-mount", {detail}));
  }
  if (switcher) {
    window.__gpuiDocs = null;
    notify(null);
  }

  if (activeInstance) {
    activeInstance.destroy();
    activeInstance = null;
  }

  if (statusEl) statusEl.textContent = `Loading verified WASM (${forceScalar ? "Scalar" : "Auto SIMD128"})...`;
  if (errEl) { errEl.hidden = true; errEl.textContent = ""; }

  const varBtn = document.getElementById("variant-toggle");
  if (varBtn) varBtn.disabled = true;
  try {
    // Both dependencies must be ready before emitting gpui-benchmark-ready.
    [activeRuntime] = await Promise.all([loadDemoRuntime(forceScalar), loadLabControls()]);
  } catch (err) {
    notify(false);
    if (errEl) {
      errEl.hidden = false;
      errEl.textContent = String(err);
    }
    if (statusEl) statusEl.textContent = "Demo verification or load failed";
    return;
  } finally {
    if (varBtn) varBtn.disabled = false;
  }

  if (varBtn) varBtn.textContent = activeRuntime.meta.hasSimd128 ? "SIMD128" : "Scalar";

  const selfRc = activeRuntime.exports.gpui_wasm_self_test();
  const initialScene = switcher
    ? Number(switcher.querySelector('[aria-selected="true"]').dataset.sceneTab)
    : pageConfig.scene_id ?? 0;

  canvasObserver?.disconnect();
  const fluid = initialScene >= 100;
  const fit = () => Math.max(280, Math.min(760, canvas.parentElement.clientWidth));
  const inspector = document.querySelector(".studio .inspector, #scene-panel details");
  canvas.dataset.captureWheel = [110,111].includes(initialScene) ? "1" : "0";
  let syncProps;
  const rangeFormat = initialScene === 110 ? new Intl.NumberFormat("en-US") : null;
  let lastRange = "";
  const mount = () => activeRuntime.mountCanvas(canvas, {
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

  try {
    activeInstance = mount();
  } catch (error) {
    notify(false);
    if (errEl) { errEl.hidden = false; errEl.textContent = String(error); }
    if (statusEl) statusEl.textContent = "Canvas unavailable";
    return;
  }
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
  const ctrlInputs = [...document.querySelectorAll("[data-prop-id]")];
  const isDark = document.documentElement.dataset.theme === "dark";
  if (!document.getElementById("ctrl-dark") && !isDark) activeInstance.setPropI32(1, 0);
  // Set bounds before the value when restoring a shared slider.
  ctrlInputs.sort((a,b) => Number(a.dataset.propKey === "value") - Number(b.dataset.propKey === "value"));

  for (const el of ctrlInputs) {
    const propId = Number(el.dataset.propId);
    const kind = el.dataset.propKind;
    const key = el.dataset.propKey;
    const valEl = document.getElementById(`val-${key}`);

    if (key === "dark") el.checked = isDark;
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

  // Capture restored values in the first agent snapshot.
  const binding = studio && connectControls(studio);
  // A variant switch reuses the existing observer and its stable IDs.
  if (remount) binding?.refresh();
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

  if (document.getElementById("btn-run-benchmarks")) {
    document.dispatchEvent(new CustomEvent("gpui-benchmark-ready", {detail:activeRuntime}));
  }

  /* Expose clean test hook for automated Node-free browser verification */
  window.__gpuiDocs = {
    runtime: activeRuntime,
    instance: activeInstance,
    pageConfig
  };
  notify(window.__gpuiDocs);
}

document.addEventListener("DOMContentLoaded", () => {
  const menuBtn = document.getElementById("menu-toggle");
  const sidebar = document.getElementById("sidebar");
  if (menuBtn && sidebar) {
    const compact = matchMedia("(max-width:900px)");
    const dismiss = document.getElementById("menu-dismiss");
    const trigger = connectControls(menuBtn);
    connectControls(dismiss);
    connectControls(sidebar);
    // Account for wrapped controls and text zoom without measuring on each click.
    const header = menuBtn.closest(".topbar");
    const geometry = new ResizeObserver(entries => {
      if (compact.matches) {
        const bar = entries.find(entry => entry.target === header);
        if (bar) {
          const height = bar.borderBoxSize?.[0]?.blockSize ?? header.offsetHeight;
          document.documentElement.style.setProperty("--compact-header", height + "px");
        }
        if (sidebar.classList.contains("open") && sidebar.contains(document.activeElement))
          document.activeElement.scrollIntoView({block:"nearest", behavior:"instant"});
      }
    });
    geometry.observe(header);
    const current = sidebar.querySelector('a[aria-current="page"]');
    if (current && sidebar.offsetWidth && !menuBtn.offsetWidth) {
      const bottom = current.getBoundingClientRect().bottom - sidebar.getBoundingClientRect().bottom;
      if (bottom > 0) sidebar.scrollTop += bottom + 16;
    }
    function setMenu(open) {
      if (open === sidebar.classList.contains("open")) return;
      sidebar.classList.toggle("open", open);
      dismiss.hidden = !open;
      menuBtn.setAttribute("aria-expanded", String(open));
      trigger.refresh();
      if (!open) geometry.unobserve(sidebar);
      if (open) {
        geometry.observe(sidebar);
        const group = current?.closest("details");
        if (group) group.open = true;
        const target = current || sidebar.querySelector("a");
        target?.focus({preventScroll:true});
        target?.scrollIntoView({block:"center", behavior:"instant"});
      }
    }
    function closeMenu() {
      setMenu(false);
      menuBtn.focus({preventScroll:true});
    }
    compact.addEventListener("change", () => setMenu(false));
    menuBtn.addEventListener("click", () => {
      if (!compact.matches) return;
      if (sidebar.classList.contains("open")) closeMenu();
      else setMenu(true);
    });
    dismiss.addEventListener("click", () => { if (!dismiss.hidden) closeMenu(); });
    sidebar.addEventListener("click", event => {
      if (event.target.closest("a")) setMenu(false);
    });
    document.addEventListener("keydown", event => {
      if (event.key === "Escape" && sidebar.classList.contains("open")) {
        closeMenu();
      }
    });
    document.addEventListener("focusin", event => {
      if (sidebar.classList.contains("open") && event.target !== menuBtn && event.target !== dismiss &&
          !sidebar.contains(event.target)) setMenu(false);
    });
  }
  const catalog = document.querySelector(".native-catalog");
  if (catalog) {
    const search = catalog.querySelector("#native-filter");
    const status = catalog.querySelector("[role=status]");
    const groups = Array.from(catalog.querySelectorAll("section"), group => {
      const category = group.querySelector("h3").textContent;
      const entries = Array.from(group.querySelectorAll("[data-native-id]"), link => ({
        link, terms:[category, link.dataset.nativeId, link.dataset.symbols, link.querySelector("strong").textContent].join(" ").toLowerCase()
      }));
      return {group, entries};
    });
    function filterCatalog() {
      const words = search.value.trim().toLowerCase().split(/\s+/);
      let count = 0;
      for (const {group, entries} of groups) {
        const before = count;
        for (const {link, terms} of entries) {
          link.hidden = !words.every(word => terms.includes(word));
          link.parentElement.hidden = link.hidden;
          if (!link.hidden) count++;
        }
        group.hidden = count === before;
      }
      status.textContent = count ? count + (count === 1 ? " entry" : " entries") : "No matches. Try another name.";
    }
    search.oninput = filterCatalog;
    catalog.querySelector("header").hidden = false;
    connectControls(catalog);
    connectControls(document.getElementById("native-viewer"));
    const account = document.querySelector(".native-guide #account");
    if (account) connectControls(account);
    connectControls(document.querySelector('.native-path a[href="#components"]'));
    filterCatalog();
  }
  const iosGuide = document.querySelector('[data-gpui-id="agent-ios-account"]');
  if (iosGuide) connectControls(iosGuide);
  const themeBtn = document.getElementById("theme-toggle");
  if (themeBtn) connectControls(themeBtn);
  const varBtn = document.getElementById("variant-toggle");
  if (varBtn) {
    varBtn.addEventListener("click", () => {
      forceScalar = !forceScalar;
      if (document.getElementById("kit-demo") || document.getElementById("perf-tabs")) {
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
  if (!initPerformance()) mountInteractiveDemo();
});

window.addEventListener("pagehide", event => {
  if (event.persisted) return;
  if (activeInstance) {
    activeInstance.destroy();
    activeInstance = null;
  }
});

function initPerformance() {
  const bar = document.getElementById("perf-tabs");
  if (!bar) return false;
  const tabs = Array.from(bar.children);
  const panels = tabs.map(tab => document.getElementById(tab.id.replace("tab-", "panel-")));
  const variant = document.getElementById("variant-toggle");
  let mounted = false;
  bar.setAttribute("role", "tablist");
  function activate(index) {
    tabs.forEach((tab, i) => {
      const selected = index === i;
      tab.tabIndex = selected ? 0 : -1;
      tab.setAttribute("aria-selected", String(selected));
      panels[i].hidden = !selected;
    });
    const live = tabs[index].id === "perf-tab-live";
    if (variant) variant.hidden = !live;
    if (live && !mounted) {
      mounted = true;
      mountInteractiveDemo();
    }
  }
  function choose(i, replace) {
    if (location.hash !== tabs[i].hash) {
      history[replace ? "replaceState" : "pushState"](null, "", tabs[i].hash);
    }
    activate(i);
    tabs[i].focus({preventScroll:true});
  }
  tabs.forEach((tab, i) => {
    const panel = panels[i];
    tab.setAttribute("role", "tab");
    tab.setAttribute("aria-controls", panel.id);
    tab.dataset.gpuiAction = "activate";
    panel.setAttribute("role", "tabpanel");
    panel.tabIndex = 0;
    tab.addEventListener("click", e => {
      if (e.ctrlKey || e.metaKey || e.shiftKey || e.altKey) return;
      e.preventDefault();
      choose(i, false);
    });
    tab.addEventListener("keydown", e => {
      const n = tabs.length;
      const next = {ArrowLeft:(i+n-1)%n, ArrowRight:(i+1)%n, Home:0, End:n-1, " ":i}[e.key];
      if (!Number.isInteger(next)) return;
      e.preventDefault();
      choose(next, e.key !== " ");
    });
    panel.querySelectorAll(".matrix-replay").forEach(host => connectControls(host));
    connectControls(panel.querySelector(".perf-return"));
    panel.querySelector(".perf-return").addEventListener("click", e => {
      if (e.ctrlKey || e.metaKey || e.shiftKey || e.altKey) return;
      e.preventDefault();
      choose(i, false);
      bar.scrollIntoView();
    });
    const jump = panel.querySelector(".report-jump");
    if (jump) {
      jump.hidden = false;
      connectControls(jump);
      jump.addEventListener("change", e => {
        if (e.target.tagName !== "SELECT") return;
        const chosen = e.target.value;
        if (!chosen) return;
        e.target.selectedIndex = 0;
        e.target.dispatchEvent(new Event("input", {bubbles:true}));
        goTo(chosen);
      });
    }
  });
  function goTo(id) {
    const heading = document.getElementById(id);
    if (!heading?.matches(".perf-panel h2[id], #desktop, #upstream, .perf-intro:not(#bench-live)")) return;
    if (location.hash !== "#" + id) history.pushState(null, "", "#" + id);
    reveal(true);
  }
  bar.addEventListener("gpui-report", e => goTo(e.detail));
  function reveal(focus = false) {
    const target = document.getElementById(location.hash.slice(1));
    if (target === bar) {
      bar.scrollIntoView();
      bar.querySelector('[aria-selected=true]')?.focus({preventScroll:true});
      return;
    }
    const idx = panels.indexOf(target?.closest(".perf-panel"));
    const previous = document.activeElement?.closest(".perf-panel");
    activate(idx < 0 ? 0 : idx);
    if (idx >= 0) {
      for (let p = target.parentElement; p; p = p.parentElement) {
        if (p.tagName === "DETAILS") p.open = true;
      }
      if (focus === true || (previous && previous !== panels[idx])) {
        if (!target.matches("a, input, select, button, textarea, [tabindex]")) target.tabIndex = -1;
        target.focus({preventScroll:true});
      }
      target.scrollIntoView({behavior:"instant"});
    }
  }
  activate(0);
  // The first fragment can be positioned before the header ResizeObserver
  // runs. Use its real height for compact, single-line toolbars as well.
  if (location.hash && matchMedia("(max-width:900px)").matches) {
    const header = document.querySelector(".topbar");
    if (header) document.documentElement.style.setProperty("--compact-header", header.offsetHeight + "px");
  }
  reveal();
  connectControls(bar);
  window.addEventListener("hashchange", reveal);
  return true;
}
