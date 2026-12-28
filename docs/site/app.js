/* GPUI-C Documentation Site Controller
 * Zero external dependencies, zero npm, zero CDN calls.
 * Supports both live HTTP ./wasm/ loading and standalone embedded base64 WASM.
 */
(function () {
  "use strict";

  // -------------------------------------------------------------------------
  // 1. Theme Toggle (Light warm-paper default / Slate Dark)
  // -------------------------------------------------------------------------
  const root = document.documentElement;
  const themeBtn = document.getElementById("theme-toggle");
  const savedTheme = localStorage.getItem("gpui_docs_theme");
  if (savedTheme === "dark") {
    root.setAttribute("data-theme", "dark");
    if (themeBtn) themeBtn.textContent = "Light Mode";
  }
  if (themeBtn) {
    themeBtn.addEventListener("click", () => {
      const dark = root.getAttribute("data-theme") === "dark";
      if (dark) {
        root.removeAttribute("data-theme");
        localStorage.setItem("gpui_docs_theme", "light");
        themeBtn.textContent = "Dark Mode";
      } else {
        root.setAttribute("data-theme", "dark");
        localStorage.setItem("gpui_docs_theme", "dark");
        themeBtn.textContent = "Light Mode";
      }
    });
  }

  // Mobile sidebar toggle
  const menuBtn = document.getElementById("mobile-menu-btn");
  const sidebar = document.getElementById("sidebar");
  if (menuBtn && sidebar) {
    menuBtn.addEventListener("click", () => sidebar.classList.toggle("open"));
    sidebar.querySelectorAll("a").forEach((a) => {
      a.addEventListener("click", () => sidebar.classList.remove("open"));
    });
  }

  // -------------------------------------------------------------------------
  // 2. Scroll-Spy Sidebar Highlighting
  // -------------------------------------------------------------------------
  const navLinks = Array.from(document.querySelectorAll(".sidebar .nav-link"));
  const sections = navLinks
    .map((a) => document.querySelector(a.getAttribute("href")))
    .filter(Boolean);

  function updateActiveNav() {
    let current = sections[0];
    const scrollPos = window.scrollY + 120;
    for (const sec of sections) {
      if (sec.offsetTop <= scrollPos) current = sec;
    }
    navLinks.forEach((a) => {
      a.classList.toggle("active", current && a.getAttribute("href") === "#" + current.id);
    });
  }
  window.addEventListener("scroll", updateActiveNav, { passive: true });
  updateActiveNav();

  // -------------------------------------------------------------------------
  // 3. Instant Full-Text Search (Ctrl+K or /)
  // -------------------------------------------------------------------------
  const searchInput = document.getElementById("doc-search");
  const searchBox = document.getElementById("search-results");
  const searchIndex = [];

  document.querySelectorAll(".doc-section").forEach((sec) => {
    const h = sec.querySelector("h1, h2");
    if (h) {
      searchIndex.push({
        title: h.textContent.trim(),
        meta: "Section • #" + sec.id,
        href: "#" + sec.id,
        text: (sec.textContent || "").toLowerCase(),
      });
    }
  });
  document.querySelectorAll(".api-card").forEach((card) => {
    const name = card.querySelector(".api-header-name")?.textContent.trim() || "";
    const dom = card.querySelector(".api-domain")?.textContent.trim() || "";
    searchIndex.push({
      title: name,
      meta: "API Header • " + dom,
      href: "#api-reference",
      text: (card.textContent || "").toLowerCase(),
    });
  });

  function runSearch(q) {
    if (!searchBox) return;
    const term = q.trim().toLowerCase();
    if (!term) {
      searchBox.classList.remove("open");
      searchBox.innerHTML = "";
      return;
    }
    const matches = searchIndex
      .filter((item) => item.title.toLowerCase().includes(term) || item.text.includes(term))
      .slice(0, 10);
    if (!matches.length) {
      searchBox.innerHTML = '<div class="search-item">No matches found</div>';
    } else {
      searchBox.innerHTML = matches
        .map((m) => `<a class="search-item" href="${m.href}">${m.title}<small>${m.meta}</small></a>`)
        .join("");
      searchBox.querySelectorAll("a").forEach((a) => {
        a.addEventListener("click", () => searchBox.classList.remove("open"));
      });
    }
    searchBox.classList.add("open");
  }

  if (searchInput) {
    searchInput.addEventListener("input", (e) => runSearch(e.target.value));
    document.addEventListener("keydown", (e) => {
      if ((e.ctrlKey && e.key.toLowerCase() === "k") || (e.key === "/" && document.activeElement !== searchInput)) {
        e.preventDefault();
        searchInput.focus();
      } else if (e.key === "Escape") {
        searchBox && searchBox.classList.remove("open");
        searchInput.blur();
      }
    });
    document.addEventListener("click", (e) => {
      if (searchBox && !searchBox.contains(e.target) && e.target !== searchInput) {
        searchBox.classList.remove("open");
      }
    });
  }

  // -------------------------------------------------------------------------
  // 4. API Reference Category Filter
  // -------------------------------------------------------------------------
  const filterBtns = document.querySelectorAll(".filter-btn");
  const apiCards = document.querySelectorAll(".api-card");
  filterBtns.forEach((btn) => {
    btn.addEventListener("click", () => {
      filterBtns.forEach((b) => b.classList.remove("active"));
      btn.classList.add("active");
      const cat = btn.getAttribute("data-cat");
      apiCards.forEach((c) => {
        c.style.display = cat === "all" || c.getAttribute("data-cat") === cat ? "" : "none";
      });
    });
  });

  // -------------------------------------------------------------------------
  // 5. LIVE Interactive GPUI-C WebAssembly Playground (Zero-Dependency!)
  // -------------------------------------------------------------------------
  function supportsSimd128() {
    try {
      return WebAssembly.validate(new Uint8Array([
        0x00, 0x61, 0x73, 0x6d, 0x01, 0x00, 0x00, 0x00,
        0x01, 0x05, 0x01, 0x60, 0x00, 0x01, 0x7b,
        0x03, 0x02, 0x01, 0x00,
        0x0a, 0x0a, 0x01, 0x08, 0x00, 0x41, 0x00, 0xfd, 0x0f, 0xfd, 0x62, 0x0b
      ]));
    } catch {
      return false;
    }
  }

  function decodeBase64ToBytes(b64) {
    const bin = atob(b64);
    const out = new Uint8Array(bin.length);
    for (let i = 0; i < bin.length; ++i) out[i] = bin.charCodeAt(i);
    return out;
  }

  async function initWasmPlayground() {
    const canvas = document.getElementById("gpui-canvas");
    const statusEl = document.getElementById("wasm-status");
    if (!canvas || !statusEl) return;
    const ctx = canvas.getContext("2d");

    const simdOk = supportsSimd128();
    const imports = { env: { now_ms: () => performance.now() } };

    let wasmBytes = null;
    try {
      if (simdOk && window.__GPUI_WASM_SIMD128_B64__) {
        wasmBytes = decodeBase64ToBytes(window.__GPUI_WASM_SIMD128_B64__);
      } else if (window.__GPUI_WASM_SCALAR_B64__) {
        wasmBytes = decodeBase64ToBytes(window.__GPUI_WASM_SCALAR_B64__);
      } else {
        const url = simdOk ? "./wasm/gpui-c-simd128.wasm" : "./wasm/gpui-c-scalar.wasm";
        const resp = await fetch(url);
        if (!resp.ok) throw new Error("HTTP " + resp.status + " loading " + url);
        wasmBytes = new Uint8Array(await resp.arrayBuffer());
      }

      const { instance } = await WebAssembly.instantiate(wasmBytes, imports);
      const ex = instance.exports;
      const memory = ex.memory;

      // Run in-WASM self-verification suite first!
      const selfRc = ex.gpui_wasm_self_test();
      if (selfRc !== 0) {
        statusEl.textContent = "WASM self-test failed with code " + selfRc;
        return;
      }

      // Reset counter cleanly after self-test click
      ex.gpui_wasm_init(800, 500);
      const ptrState = { x: -1, y: -1, down: 0, clicked: 0, forceTheme: -1 };

      function drawFrame() {
        ex.gpui_wasm_render(ptrState.x, ptrState.y, ptrState.down, ptrState.clicked, ptrState.forceTheme);
        ptrState.clicked = 0;
        ptrState.forceTheme = -1;

        const ptr = ex.gpui_wasm_fb_ptr();
        const w = ex.gpui_wasm_fb_width();
        const h = ex.gpui_wasm_fb_height();
        const rgba = new Uint8ClampedArray(memory.buffer, ptr, w * h * 4);
        ctx.putImageData(new ImageData(rgba, w, h), 0, 0);

        const elSimd = document.getElementById("tel-simd");
        const elFrame = document.getElementById("tel-frame");
        const elAllocs = document.getElementById("tel-allocs");
        const elTiles = document.getElementById("tel-tiles");
        const elSelf = document.getElementById("tel-selftest");
        if (elSimd) elSimd.textContent = ex.gpui_wasm_simd_level() === 5 ? "SIMD128" : "Scalar";
        if (elFrame) elFrame.textContent = ex.gpui_wasm_last_frame_ms().toFixed(2) + " ms";
        if (elAllocs) elAllocs.textContent = String(ex.gpui_wasm_last_frame_allocs());
        if (elTiles) elTiles.textContent = ex.gpui_wasm_last_tiles_drawn() + " / " + ex.gpui_wasm_last_draw_calls() + " cmds";
        if (elSelf) elSelf.textContent = "PASS (0)";
      }

      drawFrame();
      const kb = (wasmBytes.byteLength / 1024).toFixed(1);
      statusEl.textContent = `LIVE • ${ex.gpui_wasm_simd_level() === 5 ? "WASM SIMD128" : "WASM Scalar"} (${kb} KB, 1 import: env.now_ms) • Interactive Canvas`;

      function canvasCoords(ev) {
        const rect = canvas.getBoundingClientRect();
        return {
          x: ((ev.clientX - rect.left) / rect.width) * 800,
          y: ((ev.clientY - rect.top) / rect.height) * 500,
        };
      }

      canvas.addEventListener("pointermove", (ev) => {
        const p = canvasCoords(ev);
        ptrState.x = p.x;
        ptrState.y = p.y;
        drawFrame();
      });
      canvas.addEventListener("pointerdown", (ev) => {
        const p = canvasCoords(ev);
        ptrState.x = p.x;
        ptrState.y = p.y;
        ptrState.down = 1;
        ptrState.clicked = 1;
        drawFrame();
      });
      window.addEventListener("pointerup", () => {
        if (ptrState.down) {
          ptrState.down = 0;
          drawFrame();
        }
      });

      const btnWasmTheme = document.getElementById("wasm-toggle-theme");
      if (btnWasmTheme) {
        btnWasmTheme.addEventListener("click", () => {
          ptrState.forceTheme = ex.gpui_wasm_is_dark() === 1 ? 0 : 1;
          drawFrame();
        });
      }

      const btnWasmBench = document.getElementById("wasm-run-bench");
      const benchOut = document.getElementById("wasm-bench-output");
      if (btnWasmBench && benchOut) {
        btnWasmBench.addEventListener("click", () => {
          btnWasmBench.disabled = true;
          benchOut.textContent = "Running C23 benchmarks inside WebAssembly...";
          setTimeout(() => {
            const blendScalar = ex.gpui_wasm_bench_blend_us(518400, 0);
            const blendSimd = ex.gpui_wasm_bench_blend_us(518400, 1);
            const layout10k = ex.gpui_wasm_bench_layout_us(100, 100);
            const vlist200k = ex.gpui_wasm_bench_vlist_us(200000);
            const speedup = blendSimd > 0 ? (blendScalar / blendSimd).toFixed(2) : "1.00";
            benchOut.textContent =
              `In-Browser WASM Results (this device): ` +
              `Blend 518K px Scalar=${blendScalar.toFixed(0)} µs vs SIMD128=${blendSimd.toFixed(0)} µs (${speedup}x) | ` +
              `10K Layout=${layout10k.toFixed(0)} µs | ` +
              `200K VirtualList scroll=${vlist200k.toFixed(2)} µs`;
            btnWasmBench.disabled = false;
          }, 20);
        });
      }
    } catch (err) {
      statusEl.textContent = "WASM load error: " + (err && err.message ? err.message : String(err));
    }
  }

  initWasmPlayground();
})();
