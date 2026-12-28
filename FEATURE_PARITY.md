# Feature Parity Matrix (GPUI & GPUI-Kit → GPUI-C)

Reference commits inspected locally on 2026-12-28:
- `zed-industries/gpui` (Apache-2.0)
- `longbridge/gpui-kit` (Apache-2.0)
- `olgunozoktas/antt-polyglot` — *Inaccessible (private repo, HTTP 403 `Resource not accessible by integration`); see `ANTT_RESULTS.md`.*

Status legend:
- `[x]` Implemented, unit/integration tested, sanitizer-verified
- `[~]` Partial or platform-bounded (exact scope stated in Notes)
- `[ ]` Not yet implemented (planned)

## 1. GPUI Core Parity

| Feature | Reference (`zed-industries/gpui`) | GPUI-C Module | Status | Notes |
|---|---|---|---|---|
| Generational Entity Map | `app/entity_map.rs` (`SlotMap`) | `include/gpui/handle.h`, `src/reactive/entity_store.c` | [x] | 64-bit generational handles (index+gen+tag), type-checked, TLA+ & conformance tested |
| Frame Element Arena | `arena.rs` (`Arena`, `Chunk`) | `include/gpui/memory.h`, `src/core/memory.c` | [x] | Double-buffered frame arena + POSIX `mmap`/`mprotect` reserve; 0 steady-state heap allocs verified |
| Reactive Observation & Effects | `app.rs`, `subscription.rs` | `include/gpui/reactive.h`, `src/reactive/reactive_graph.c` | [x] | Acyclic DAG, Kahn topological flush, re-entrancy guard, multi-window epoch; TLA+ verified |
| 3-Phase Element Pipeline | `element.rs` (`request_layout`/`prepaint`/`paint`) | `include/gpui/app.h`, `src/app/app.c` | [x] | Frame step drains events, flushes reactive graph, runs render callback & submits scene |
| Flexbox & Grid Layout | `taffy.rs` | `include/gpui/layout.h`, `src/layout/layout_engine.c` | [x] | SoA engine, Flex + Grid, dirty subtree pruning, constraint memoization, `DISPLAY_NONE` |
| Scene & Primitive Batching | `scene.rs` (`Quad`, `Shadow`, `Sprite`) | `include/gpui/scene.h`, `src/scene/scene.c` | [~] | Quads, shadows, mono sprites, viewport culling, dirty rects; vector `Path`/`PolychromeSprite` planned |
| Content Masks & Clipping | `scene.rs` (`ContentMask`) | `src/scene/scene.c`, `src/renderer/sw_renderer.c` | [x] | 32-level stack-based scissor intersection with NaN-safe clamping |
| Hitboxes & Spatial Hit Testing | `window.rs`, `scene.rs` (`HitboxId`) | `src/scene/spatial_index.c`, `src/app/event.c` | [x] | Arena-allocated 8×8 CSR grid spatial index with descending Z-order hit queries |
| Keymap, Focus & Action Dispatch | `focus.rs`, `key_dispatch.rs`, `action.rs` | `include/gpui/event.h`, `src/app/event.c` | [x] | Coalescing pointer/scroll event queue, keymap dispatch, window focus tracking |
| Text Shaping & Rasterization | `text_system.rs` | `include/gpui/text.h`, `src/text/text_engine.c` | [x] | HarfBuzz + FreeType2 + FriBidi (with ASCII fast path) + Fontconfig + shelf-packed A8 Glyph Atlas |
| Large Document Buffer | `ropey` / `sum_tree` | `src/text/piece_table.c` | [x] | Piece Table with SWAR newline counter & undo/redo; benchmarked on 1,000,000 lines |
| Animations & Springs | `spring.rs`, `easing.rs` | `src/app/animation.c` | [x] | Linear, cubic in-out, out-expo easing + damped spring physics with NaN/dt guards |
| Task Scheduler & Executors | `executor.rs`, `gpui_scheduler` | `include/gpui/scheduler.h`, `src/platform/scheduler.c` | [x] | Lock-free SPSC/MPSC queues, bounded worker pool, cancellation, `CLOCK_MONOTONIC` idle sleep, TLA+ verified |
| Headless Test Platform | `test.rs` | `src/platform/platform_headless.c` | [x] | Deterministic event injection, frame stepping, golden PNG export & pixel diff |
| Native Linux Platform (X11) | `gpui_platform_linux` | `src/platform/platform_x11.c` | [~] | Real libX11 bridge compiled & linked; interactive display presentation not executed in headless VM |
| Native Linux Wayland Platform | `gpui_platform_linux` | `include/gpui/platform.h` | [ ] | Platform vtable contract defined; Wayland client bridge planned |
| GPU Renderer (Vulkan 1.3) | `gpui_renderer_wgpu` | `src/renderer/vk_renderer.c` | [~] | Dynamic `libvulkan.so.1` runtime ICD/device probe implemented; GPU draw pipeline planned (reports SW fallback honestly) |
| Software SIMD Tile Renderer | N/A (GPUI-C addition) | `src/renderer/sw_renderer.c` | [x] | 2-pass CSR tile binner + AVX-512/AVX2/SSE4.2/WASM128 alpha blend, SDF rounded rect/shadow, dirty rects, PNG |
| WebAssembly (Zero-Node.js + SIMD128) | `gpui_platform_web` | `src/simd/simd_wasm.c`, `wasm/`, `scripts/build_wasm.sh` | [x] | Standalone `clang --target=wasm32 + wasm-ld` (111 KB Scalar, 119 KB SIMD128, 1 import `env.now_ms`); browser-verified 7.05× blend speedup & 0 steady-state allocs |
| macOS Metal / Win32 D3D12 | `gpui_platform_{macos,windows}` | `include/gpui/platform.h` | [ ] | Platform vtable & portable C23 core ready; non-Linux native bridges require target host SDKs |

## 2. GPUI-Kit Component Parity

| Component | Reference (`longbridge/gpui-kit`) | GPUI-C (`include/gpui/kit.h`) | Status | Notes |
|---|---|---|---|---|
| Semantic Theme & Tokens | `theme/` | `src/kit/theme.c` | [x] | Light & Dark palettes, typography sizes, border radii |
| Button (variants/states) | `button/` | `src/kit/widgets.c` | [x] | Primary, Secondary, Ghost, Danger; hover/active/disabled + immediate A11y focus |
| Badge & Toast | `badge.rs`, `toast.rs` | `src/kit/widgets.c` | [x] | Pill badges and notification toasts |
| Checkbox & Switch | `checkbox.rs`, `switch.rs` | `src/kit/widgets.c` | [x] | Pointer toggle + A11y checked state (`RadioGroup` planned) |
| Slider & Progress | `slider.rs`, `progress/` | `src/kit/widgets.c` | [x] | Continuous clamped drag slider + progress bar with NaN guards |
| Code Editor | `input/` | `src/kit/editor.c` | [x] | Piece-Table backed, UTF-8 codepoint-aware backspace, 1M-line viewport rendering |
| Tabs & Accordion Header | `tab/`, `accordion.rs` | `src/kit/widgets.c` | [x] | Single-active tab bar switching + expandable accordion header |
| Dialog Overlay | `dialog/` | `src/kit/widgets.c` | [~] | Modal backdrop scrim + dialog card + opaque hitbox; Popover/Tooltip planned |
| VirtualList (Variable Height) | `virtual_list.rs` | `src/kit/virtual_list.c` | [x] | Fenwick Tree `O(log N)` prefix sum & scroll re-clamp; benchmarked at 1,000,000 items |
| DataTable (Virtual Rows) | `table/` | `src/kit/table.c` | [~] | Virtualized 100K+ rows & resizable columns implemented; column sorting comparator planned |
| Dock & Resizable Split Panes | `dock/`, `resizable/` | `src/kit/dock.c` | [x] | Binary split tree layout & rendering with bounded depth and ratio clamping |
| Tree View | `tree.rs` | N/A | [ ] | Planned (can compose over `gpui_virtual_list_t` + accordion headers) |
| Accessibility Tree (A11y) | `base/src/a11y_cache.rs` | `src/kit/a11y.c` | [x] | Roles, NUL-safe labels, focus/checked/expanded/disabled states, bounds |
