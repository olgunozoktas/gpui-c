# Feature Parity Matrix (GPUI, GPUI-Kit & GSAP-C → GPUI-C)

Reference commits pinned & verified locally:
- `zed-industries/gpui` (Apache-2.0)
- `longbridge/gpui-kit` (Apache-2.0)
- `olgunozoktas/gsap-c` (`f234a8d2daaf633b45c752640926923e0777d1fb`, MIT, SHA-256 verified offline archive)
- `olgunozoktas/antt-polyglot` (`200ff8c1838629ce06019e3c53d438ccb528b489`, Apache-2.0; see `ANTT_RESULTS.md`)

Status legend:
- **Complete**: Implemented, exercised, and verified on target
- **Partial**: Functional subset verified; exact boundary stated in Notes
- **Unavailable**: Native-only or platform-excluded by design
- **Unverified**: Not yet executed on target host/engine

## 1. GPUI Core & Platform Matrix

| Feature | Native | Web Scalar | Web SIMD128 | A11y Status | Test / Evidence | Notes |
|---|---|---|---|---|---|---|
| Generational Entity Map (`src/reactive/entity_store.c`) | Complete | Complete | Complete | N/A | `test_handle_tla_conformance`, `HandleStore.tla` | 64-bit generational handles (index+gen+tag) |
| Frame Element Arena (`src/core/memory.c`) | Complete | Complete | Complete | N/A | `test_memory`, `gpui_wasm_self_test` | Double-buffered arena; 0 steady-state heap allocs/frame |
| Reactive DAG & Epoch Flush (`src/reactive/reactive_graph.c`) | Complete | Complete | Complete | Complete | `test_reactive`, `ReactiveGraph.tla` | Kahn topological flush; preserves idle-frame skip |
| Timed Frame Loop & Single Clock (`src/app/app.c`) | Complete | Complete | Complete | Complete | `animated_dashboard`, `GsapBridgeLifecycle.tla` | `gpui_window_step_frame_timed`; stops rAF when idle |
| SoA Flexbox & Grid Layout (`src/layout/layout_engine.c`) | Complete | Complete | Complete | Complete | `test_layout`, `/components/layout/` | Cache-aligned SoA with dirty subtree pruning |
| Scene & Content Mask Clipping (`src/scene/scene.c`) | Complete | Complete | Complete | N/A | `test_scene_renderer` | 32-level scissor stack, dirty rects, viewport culling |
| Spatial Grid Hit Testing (`src/scene/spatial_index.c`) | Complete | Complete | Complete | Complete | `test_scene_renderer`, `test_widgets_e2e` | Arena 8x8 CSR grid, descending Z-order queries |
| Text Shaping & Glyph Atlas (`src/text/text_engine.c`) | Complete | Partial | Partial | Complete | `test_text`, `/components/text-engine/` | Optional FreeType2, HarfBuzz and FriBidi on Linux. Native fallback and WASM use 121 embedded Noto Sans glyphs with Turkish Latin support, no network fonts and no complex shaping. |
| Piece-Table Document Buffer (`src/text/piece_table.c`) | Complete | Complete | Complete | Complete | `test_text`, `/components/code-editor/` | SWAR newline count, undo/redo, 1M-line tested |
| Built-in Easing & Springs (`src/app/animation.c`) | Complete | Complete | Complete | Complete | `animated_dashboard` (`GSAP=OFF`) | Always preserved when `GPUI_ENABLE_GSAP=OFF` |
| Optional GSAP-C Adapter (`src/app/gsap_adapter.c`) | Complete | Complete | Complete | Complete | `test_gsap_adapter`, `GsapBridgeLifecycle.tla`, `/animation-lab/` | Single binary/WASM; bounded recycling (10K cycles); reduced motion; 0 symbols when OFF |
| Software SIMD Tile Renderer (`src/renderer/sw_renderer.c`) | Complete | Complete | Complete | N/A | `test_simd`, `inspect_wasm.py` | 2-Pass CSR 64x64 tiles; Scalar has 0 SIMD128 opcodes; SIMD128 verified |
| Browser Platform (`src/platform/platform_web.c`) | Complete | Complete | Complete | Complete | `gpui_wasm_self_test`, `_site/` | `gpui_platform_vtable_t`, multi-instance ABI v2, Canvas 2D |
| Headless Platform (`src/platform/platform_headless.c`) | Complete | Complete | Complete | Complete | `test_widgets_e2e`, `animated_dashboard` | Deterministic event replay & framebuffer hash |
| Linux X11 Platform (`src/platform/platform_x11.c`) | Partial | Unavailable | Unavailable | Partial | Compiled/linked native | Interactive X11 display pending Xvfb/desktop runner (queued next) |
| Linux Wayland / Win32 / macOS / Mobile | Planned | Unavailable | Unavailable | Planned | Queued in Native Platforms milestone | Core C23 ABI & vtable ready |
| Vulkan GPU Backend (`src/renderer/vk_renderer.c`) | Partial | Unavailable | Unavailable | N/A | Dynamic `libvulkan.so.1` probe | Falls back cleanly to `GPUI_BACKEND_SOFTWARE_SIMD` |

## 2. GPUI-Kit Component Parity (100% Catalog-Reconciled)

| Component | Native | Web Scalar | Web SIMD128 | A11y Status | Live Docs Route | Notes |
|---|---|---|---|---|---|---|
| Button (`gpui_kit_button`) | Complete | Complete | Complete | Complete (`role=button`) | `/components/button/` | 4 semantic variants, disabled state |
| Checkbox (`gpui_kit_checkbox`) | Complete | Complete | Complete | Complete (`role=checkbox`) | `/components/checkbox/` | Pointer toggle, `aria-checked` |
| Switch (`gpui_kit_switch`) | Complete | Complete | Complete | Complete (`role=switch`) | `/components/switch/` | Instant pill toggle |
| Slider (`gpui_kit_slider`) | Complete | Complete | Complete | Complete (`role=slider`) | `/components/slider/` | Clamped range drag + live property controls |
| Progress (`gpui_kit_progress`) | Complete | Complete | Complete | Complete (`role=progressbar`) | `/components/progress/` | Normalized `[0..1]` bar |
| Badge (`gpui_kit_badge`) | Complete | Complete | Complete | Partial (static text) | `/components/badge/` | Semantic status pills |
| Tabs (`gpui_kit_tabs`) | Complete | Complete | Complete | Complete (`role=tab`) | `/components/tabs/` | Single-active tab bar |
| Accordion (`gpui_kit_accordion_header`) | Complete | Complete | Complete | Complete (`aria-expanded`) | `/components/accordion/` | Collapsible disclosure header |
| Dialog (`gpui_kit_dialog_overlay`) | Complete | Complete | Complete | Complete (`role=dialog`) | `/components/dialog/` | Backdrop scrim + focus-restoring pattern |
| Toast (`gpui_kit_toast`) | Complete | Complete | Complete | Partial (`aria-live=polite`) | `/components/toast/` | Non-blocking notification banner |
| VirtualList (`gpui_vlist_*`) | Complete | Complete | Complete | Complete (bounded visible rows) | `/components/virtual-list/` | 1,000,000 logical rows via Fenwick Tree `O(log N)` |
| DataTable (`gpui_table_*`) | Complete | Complete | Complete | Complete (`role=table`) | `/components/data-table/` | 100K+ virtualized rows, column resize, deterministic zero-alloc `O(N log N)` Heapsort (`gpui_table_sort`) |
| CodeEditor (`gpui_editor_*`) | Complete | Complete | Complete | Partial (canvas keyboard input) | `/components/code-editor/` | Piece-Table live editing; IME composition bridge partial |
| Dock (`gpui_dock_*`) | Complete | Complete | Complete | Partial | `/components/dock/` | Fixed-capacity split pane tree, zero heap allocs |
| Theme Tokens (`gpui_kit_theme_*`) | Complete | Complete | Complete | Complete | `/components/theme/` | Dark & Light semantic palettes |
| Accessibility Tree (`gpui_a11y_*`) | Complete | Complete | Complete | Complete | `/components/accessibility/` | Mirrored live to semantic ARIA DOM in browser |
| Fuzzy Command Scorer (`gpui_kit_fuzzy_score`) | Complete | Complete | Complete | Complete | `test_security_hardening` | Zero-alloc case-insensitive subsequence + word-boundary matcher |
| Keyboard Focus Ring (`gpui_focus_ring_*`) | Complete | Complete | Complete | Complete | `test_security_hardening` | Zero-alloc Tab / Shift+Tab focus ring with AnTT-verified wraparound |
| Plugin Registry ABI v1 (`gpui_plugin_*`) | Complete | Complete | Complete | N/A | `test_extensions` | Version-gated plugin lifecycle (LIFO shutdown, frame/event hooks) |
| Fast Buffer Writer (`gpui_strbuf_t`) | Complete | Complete | Complete | N/A | `test_extensions` | Zero-`snprintf` LUT writer powering 8× faster HTML/SVG/React/Vue export |
