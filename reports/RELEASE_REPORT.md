# GPUI-C WebAssembly, Optional GSAP-C & GitHub Pages — Release Verification Report

> **Repository:** `olgunozoktas/gpui-c` (`v0.2.0`, base revision `f83af1de6adff0a384241f3c59b68198b47fc444`, local working tree)
> **GitHub Actions Workflows:** Disabled (`disabled_manually` remotely; `.github/workflows/` removed locally per explicit user directive)
> **Push / Publish / Signing:** Not executed (held pending explicit user authorization)

---

## Executive Answers (6 First-Page Questions)

### 1. Does the Node-free CMake + Ninja pipeline build, test, and package all 6 configurations?
**Status: `passed`**
Zero Node.js, npm, npx, Emscripten, Yarn, pnpm, Bun, Deno, or JS bundlers are used anywhere in configuration, compilation, testing, packaging, or docs generation.

| # | Preset | GSAP-C | Output / Verification | Status |
|---|---|---|---|---|
| 1 | `release` | `OFF` | `libgpui_c.{a,so}` (0 `gsap` symbols), **11/11** CTest passed, `animated_dashboard` (`idle_skips=1, steady_allocs=0, fb_hash=0x220bfe35`) | `passed` |
| 2 | `release-gsap` | `ON` | `libgpui_c.{a,so}`, **12/12** CTest passed (incl. `test_gsap_adapter` 10,000 recycle cycles + `start_paused` + 300-event batch + concurrent reduced-motion), `animated_dashboard` (`idle_skips=1, steady_allocs=0, recycles=8, fb_hash=0x375380b8`) | `passed` |
| 3 | `web-scalar` | `OFF` | `dist/web/gpui-c-scalar.wasm` (`141,109 B`, `simd128_ops=0`, `gsap_exports=0`, import `['env.now_ms']`) | `passed` |
| 4 | `web-simd128` | `OFF` | `dist/web/gpui-c-simd128.wasm` (`148,547 B`, `simd128_ops=1840`, `gsap_exports=0`, import `['env.now_ms']`) | `passed` |
| 5 | `web-scalar-gsap` | `ON` | `dist/web-gsap/gpui-c-scalar.wasm` (`197,652 B`, `simd128_ops=0`, `gsap_exports=27`, import `['env.now_ms']`) | `passed` |
| 6 | `web-simd128-gsap` | `ON` | `dist/web-gsap/gpui-c-simd128.wasm` (`205,843 B`, `simd128_ops=2053`, `gsap_exports=27`, import `['env.now_ms']`) | `passed` |
| + | `asan-ubsan-gsap` | `ON` | GCC ASan+UBSan+LSan **12/12** CTest passed (0 leaks, 0 UB) | `passed` |
| + | Downstream Consumer | `ON` & `OFF` | `./scripts/verify_downstream_install.sh`: standalone C consumer compiles & runs via installed `<gpui/gpui.h>`, `<gpui/gsap.h>`, `pkg-config`; `GSAP=OFF` install cleanly excludes `gsap.h` and `GPUI_HAS_GSAP` | `passed` |

### 2. Is the supply chain offline-verifiable, reproducible, and fail-closed?
**Status: `passed`**
- **Pinned offline dependency (`deps/manifest.json`)**: `gsap-c` pinned to full 40-char commit `f234a8d2daaf633b45c752640926923e0777d1fb` (MIT), archive `deps/cache/gsap-c-f234a8d2daaf633b45c752640926923e0777d1fb.tar.gz`, SHA-256 `a8f60d548448a58142807f49699b5aa694fd9dc9f6ff0de8034fe545d31f810e`.
- **Negative failure fixtures (`./scripts/test_supply_chain_failures.sh`)**: **8/8 passed** (1 positive offline prepare/verify + 7 negative fixtures: missing archive in offline mode, corrupted archive byte, wrong manifest SHA-256, floating non-pinned revision, stale extracted tree stamp, tar `../` path-traversal inside valid-SHA-256 archive, tar symlink entry inside valid-SHA-256 archive).
- **2-Directory Clean Reproducibility (`./scripts/check_reproducibility.sh`, `reports/reproducibility.json`)**: **bit-for-bit identical** across two clean distinct build paths (`/tmp/gpui_repro_alpha_*` vs `/tmp/gpui_repro_beta_path_longer_*`):
  - `gpui-c-scalar.wasm` SHA-256: `31660315f3b240c1b715b8aa726c2ab02cb525462317c6920753a3ab7458e6c7`
  - `gpui-c-simd128.wasm` SHA-256: `f546661a6517757c0de59474b2ac77e65f16d498a46856f1d3563c18e4dcdb0b`
- **SBOM & Provenance**: Per-variant CycloneDX 1.5 SBOM and build provenance generated in `dist/web{,-gsap}/{sbom.cdx.json,provenance.json}` and `reports/{sbom-nogsap.cdx.json,sbom-gsap.cdx.json,sbom.cdx.json,provenance-nogsap.json,provenance-gsap.json,provenance.json}` (`Apache-2.0` for GPUI-C, `MIT` for optional GSAP-C).
- **Runtime Integrity**: `wasm/gpui-c.js` fail-closes if `crypto.subtle` is unavailable or if the fetched `.wasm` SHA-256 does not match `manifest.json` before calling `WebAssembly.instantiate()`.

### 3. Does the GitHub Pages site cover 100% of the component catalog with live C23 WASM demos under `/gpui-c/` and strict CSP?
**Status: `passed` (static verification + live Chromium webview); `skipped` (Firefox, WebKit/Safari, physical iOS/Android browsers unavailable in this Linux VM); `pending authorization` (remote Pages publication)**
- **Catalog reconciliation (`scripts/verify_docs_site.py`, `reports/docs_coverage.json`)**:
  - **22** catalog entries (`20` browser-capable + `2` explicitly marked native-only: `x11-platform`, `vulkan-renderer`), **12/12** `gpui_kit_*` symbols from `include/gpui/kit.h` reconciled, **28** static HTML files verified, **0** broken links, **0** inline `<script>`, **0** remote CDNs, **0** unsafe DOM sinks (`innerHTML`, `outerHTML`, `insertAdjacentHTML`, `document.write`, `eval(`, `new Function`).
  - `_site/wasm/SHA256SUMS`: **6/6 files OK** (`gpui-c-scalar.wasm`, `gpui-c-simd128.wasm`, `gpui-c.js`, `gpui-c.d.ts`, `inspect-scalar.json`, `inspect-simd128.json`), verified by `sha256sum -c` and `package_web.py verify --out-dir _site/wasm --expect-gsap yes`.
- **Live Browser Verification (`http://127.0.0.1:8787/gpui-c/`, Chromium webview)**:
  - **0** console errors, **0** page errors, **0** failed requests, **0** CSP violations.
  - **Auto SIMD128 activation**: `Variant: SIMD128 (201.0 KB) | Heap Allocs: 0 | Self-Test: PASS | GSAP-C: ON (bindings=18, active=0)`.
  - **Live Browser Benchmarks (device-dependent observation, Performance Lab)**:
    - Alpha Blend 518,400 px Scalar: `3630.0 us` -> Active SIMD128: `1160.0 us` (**3.13x** speedup)
    - SoA Layout 1,051 nodes: `200.0 us`
    - Fenwick VirtualList 200K seek: `1.50 us`
  - **Responsive Mobile (`390x844`)**: Zero horizontal overflow; controls, Share `#cfg=`, Reset, and A11y DOM mirror verified live.

### 4. Does the shared Animated Dashboard achieve Native ↔ WebAssembly and Scalar ↔ SIMD128 parity?
**Status: `passed`**
- **Native GSAP-ON (`reports/parity_native_gsap_on.json`)**: 40 frames, `idle_skips=1`, `steady_frame_allocs=0`, `row_recycles=8`, final `sidebar_w=220.000000`, final `bar0=152.000000`.
- **Browser WASM SIMD128**: `rc=0 | samples=40 | final sidebar_w=220.0000 | final bar0=152.0000 | fb_hash=0xc12bdc62`.
- **Browser WASM Scalar**: `rc=0 | samples=40 | final sidebar_w=220.0000 | final bar0=152.0000 | fb_hash=0xc12bdc62`.
- **Note on Native vs WASM framebuffer hash**: Native builds shape text via system FreeType2/HarfBuzz/FriBidi while freestanding WASM uses the zero-network embedded 5x7 glyph atlas; therefore Native↔WASM parity is verified on exact layout geometry, idle-skip count, zero steady-state allocations, and row recycling, while Scalar↔SIMD128 parity is verified bit-exact (`0xc12bdc62 == 0xc12bdc62`).

### 5. What formal verification tools actually ran and passed?
**Status: `passed`**
- **AnTT Polyglot v2.0.0** (`olgunozoktas/antt-polyglot` @ `200ff8c1838629ce06019e3c53d438ccb528b489`):
  - `src/core/gpui_verified.c`: **25 proved [8 contracts, 17 guards], 0 refused, 0 skipped** (`reports/antt/gpui_verified.{txt,json}`)
  - `deps/src/gsap-c/src/gsap_verified.c`: **76 proved [26 contracts, 50 guards], 0 refused, 0 skipped** (`reports/antt/gsap_verified.txt`)
  - Combined: **101 kernel-proved obligations, 0 refused, 0 skipped**.
- **TLA+ / TLC** (`./specs/tla/run_tlc.sh`, `reports/tla/` & `reports/formal/`): **7/7 models passed with 0 errors** (including `GsapBridgeLifecycle.tla`: initial counterexample on `IdleSchedulesNoFrame` archived in `reports/formal/tlc_gsap_bridge_counterexample.log`, fixed in `UnbindImmediate`, re-verified with 3,376 states generated / 1,116 distinct states / 0 errors).
- **CBMC 5.95.1** (`tests/cbmc/verify_core.c`, `reports/formal/cbmc_core.log`): **0 of 48 failed — `VERIFICATION SUCCESSFUL`** (bounds, pointer, signed/unsigned overflow, div-by-zero checks).

### 6. Were all 5 independent clean-context reviewer findings resolved?
**Status: `passed` (all Critical, High, and Medium findings remediated and re-verified)**

| Reviewer | Scope | Initial Verdict | Key Findings Remediated |
|---|---|---|---|
| Reviewer 1 | CMake & Node-Free Closure | CONDITIONAL | Excluded `gsap.h` on `GSAP=OFF` install; parameterized `gpui-c.pc.in` with `@CMAKE_INSTALL_LIBDIR@` & `@GPUI_PC_CFLAGS@`; added `DEPENDS gpui_web_module` on `web_package`; added per-variant SBOM/provenance & `--expect-gsap`. |
| Reviewer 2 | Supply-Chain & CSP | CONDITIONAL | Added fail-closed SHA-256 check in `gpui-c.js`; hardened tar extraction against symlinks/hardlinks/devices/traversal + added Tests 7 & 8; copied all manifest files into `_site/wasm/`; fixed Apache-2.0 SBOM/footer license; expanded `verify_docs_site.py` to check all manifest entries & DOM sinks. |
| Reviewer 3 | Web Platform & A11y | FAIL | Fixed **CRITICAL** `detectWasmSimd128()` bytecode (`0xfd 0x62` — SIMD128 now auto-activates with 3.13x blend speedup); added `wasm_libc.c` overflow + double-free + `%x` + trailing-`%` guards; fixed `gpui_web_create` OOM cleanup, `pointerup` forwarding, initial `_present()`/`_syncA11y()`, and render-time animation rAF wakeup. |
| Reviewer 4 | GSAP-C & Formal Verification | FAIL | Fixed `GSAP_TW_FLAG_START_PAUSED` (`1u<<14`); drained pre-tick 0-dur/reduced-motion buffers before `gsap_tick`; preallocated `ev_scratch[max_events]`; cleared `cb->active` before user callback; propagated `last_step_changed` for shared `frame_token`; wired `gpui_verified_binding_*` & `gpui_verified_ring_next`; fixed CBMC `VERIFICATION SUCCESSFUL` & added `GsapBridgeLifecycle` to `run_tlc.sh`; added 4 regression tests in `test_gsap_adapter.c`. |
| Reviewer 5 | Parity, Perf & Downstream | FAIL | Replaced Performance Lab table with exact verbatim 8-row medians from `reports/benchmarks/gpui_c_vs_gpui_rust.txt` (including Rust-faster rows); fixed `gpui_web_run_parity_trace` isolated window clock so Native & WASM match `bar0=152.0000` verbatim; aligned `docs/catalog.json` statuses (`partial` for `data-table`, `x11-platform`, `vulkan-renderer`); verified `GSAP=ON` & `GSAP=OFF` downstream installs. |

---

## Explicitly Skipped / Pending Checks (Honest Scope)
- **Non-Chromium Browser Engines (Firefox, Safari/WebKit, mobile iOS/Android hardware)**: `skipped` — this Linux DevBox only provides a headless Chromium webview; cross-browser testing requires desktop Firefox/Safari and physical mobile devices.
- **Remote Git Push / GitHub Pages Publication / Artifact Signing**: `blocked (awaiting explicit user authorization)` — local `_site/` artifact is fully built and verified under `/gpui-c/`.
