# GPUI-C Architecture

GPUI-C is an ISO C23 native, cross-platform, data-oriented GUI framework modeled after the hybrid immediate/retained architecture of **Zed GPUI** (`zed-industries/gpui`) and the layered component architecture of **GPUI-Kit** (`longbridge/gpui-kit`).

## 1. Architectural Pillars

1. **Pure ISO C23 Core & Stable C ABI** (`include/gpui/*.h`):
   - Public API is strictly ISO C23 (`-std=c23`/`-std=c2x`) and C++20-compatible (`g++ -std=c++20 -Wall -Wextra -Werror` verified).
   - Fixed-width `gpui_status_t : int32_t` error enum, opaque resource structs, and 64-bit generational handles (`gpui_handle_t`).
   - `-fvisibility=hidden` with explicit `GPUI_API` exports (`GPUI_STATIC` supported for static builds).
   - Zero Undefined Behavior; checked arithmetic via C23 `<stdckdint.h>` with portable overflow-safe fallbacks.
2. **Zero-Allocation Steady-State Frame Pipeline**:
   - Double-buffered frame arenas (`gpui_frame_arena_t`) flip each frame with `O(1)` bump reset and zero `malloc`/`free` calls.
   - Arena storage reserves virtual address space on POSIX via `mmap(PROT_NONE)` with lazy page commitment via `mprotect(PROT_READ|PROT_WRITE)` (portable heap fallback on non-POSIX targets).
   - Long-lived entities and fixed-size objects use power-of-two stride slab allocators (`stride_shift` eliminates 64-bit division on free) and generational slot maps (`gpui_slot_map_t`).
   - Debug tracking allocator (`gpui_debug_allocator_t`) enforces `frame_allocs == 0` in steady-state E2E tests and checks leak-free teardown (`live_allocs == 0`).
3. **Hybrid Immediate + Retained Execution**:
   - Retained application state lives in generational Entities (`gpui_entity_store_t`) with fine-grained DAG dependency tracking (`gpui_reactive_graph_t`, Kahn topological flush, re-entrancy guard, and monotonic `epoch` counter for multi-window invalidation).
   - Dirty flag propagation marks only affected subtrees; unchanged subtrees reuse cached layout boxes and skip idle frames completely.
   - Three-phase element lifecycle mirroring GPUI: `request_layout` → `prepaint` → `paint`.
4. **Data-Oriented SoA Layout Engine (`gpui_layout_engine_t`)**:
   - Flexbox & Grid node properties split into hot Structure-of-Arrays buffers (`out_x/y/w/h`, `flags`, cached constraints) and style arrays.
   - Constraint memoization (`cached_avail_w/h`, `cached_ox/oy`) + dirty subtree bitflags skip unchanged subtrees in `O(1)`.
   - Single-pass flex child measurement with hoisted `1.0f / total_grow` reciprocal, `GPUI_DISPLAY_NONE` exclusion in both Flex and Grid modes, NaN/Inf guards, and `MAX_LAYOUT_DEPTH = 256` recursion cap.
5. **High-Throughput Text Engine (`gpui_text_engine_t`)**:
   - Piece Table (`gpui_piece_table_t`) with 8-byte SWAR newline counting, shorter-half split scanning, single-pass delete compaction, and O(1) undo/redo for 1,000,000+ line documents.
   - HarfBuzz shaping + FreeType2 (`FT_PIXEL_MODE_GRAY`) rasterization + FriBidi bidirectional layout (with ASCII fast-path bypass) + Fontconfig system font discovery.
   - Shelf-packed monochrome A8 Glyph Atlas (`uint16_t` bounds-checked coordinates) with exact byte-verified open-addressed shaping cache.
   - Runtime-dispatched SIMD UTF-8 validation with resumable non-ASCII scalar validation.
6. **Runtime-Dispatched SIMD Kernel Layer (`gpui_simd_ops_t`)**:
   - Compiled as isolated translation units with per-TU ISA flags (`simd_scalar.c`, `simd_sse42.c`, `simd_avx2.c`, `simd_avx512.c`) so portable builds never emit unsupported instructions in shared code.
   - Runtime CPUID + XGETBV (`OSXSAVE` + XMM/YMM/ZMM OS-state) detection runs once at startup and caches a lock-free `g_active_ops` pointer.
   - Accelerated kernels: premultiplied RGBA8 alpha blending, SoA AABB hit testing (with in-register vectorized mask packing), batch rectangle intersection, 4x4 affine matrix transforms, and UTF-8 validation.
7. **Command-Buffered Scene & Tile-Based Renderer (`gpui_scene_t`, `gpui_renderer_t`)**:
   - Scene emits arena-allocated flat primitive arrays (`Quad`, `Shadow`, `MonoSprite`) with scissor stack clipping, NaN/Inf-safe viewport culling, dirty-rectangle tracking, and a grid spatial hitbox index (`gpui_spatial_index_t`).
   - **Tile-Based SIMD Software Renderer (`sw_renderer.c`)**: 64×64 pixel tiles with a **2-pass Compressed Sparse Row (CSR) per-tile command binner** (eliminating `O(T × C)` full-scene scans per tile), anti-aliased SDF rounded rectangles, borders, box shadows, glyph sprites, partial dirty-rect redraw, strict device-loss state machine (`DEV_HEALTHY`/`DEV_LOST`), and libpng golden screenshot export.
   - **Vulkan Runtime Probe (`vk_renderer.c`)**: Dynamically loads `libvulkan.so.1` via `dlopen` to enumerate real Vulkan 1.x devices at runtime. A full GPU Vulkan command-buffer draw pipeline is not yet implemented; `GPUI_BACKEND_AUTO` selects the SIMD software backend honestly (`active_backend == GPUI_BACKEND_SOFTWARE_SIMD`), and explicit `GPUI_BACKEND_VULKAN` requests return `nullptr` rather than silently misreporting a GPU backend.
8. **GPUI-Kit C Component System (`gpui_kit_*`)**:
   - Semantic Light/Dark theme tokens (`src/kit/theme.c`).
   - Core controls: Button (4 variants), Checkbox, Switch, Slider, Progress, Badge, Tabs, Accordion header, Dialog overlay (with modal scrim hitbox), Toast (`src/kit/widgets.c`).
   - Variable-height VirtualList supporting 1,000,000+ items in `O(log N)` via Fenwick Tree (`src/kit/virtual_list.c`).
   - Virtualized DataTable with resizable columns (`src/kit/table.c`).
   - Piece-Table Code Editor with UTF-8 codepoint-aware backspace (`src/kit/editor.c`).
   - Binary-tree Dock / Resizable Split Panes (`src/kit/dock.c`).
   - Accessibility Tree (`gpui_a11y_tree_t`, `src/kit/a11y.c`).

## 2. Layer Diagram

```text
+-----------------------------------------------------------------------+
|  Application / Examples (dashboard_app, code_editor_demo, stress_100k)|
+-----------------------------------------------------------------------+
|  GPUI-Kit C (Theme, Widgets, VirtualList, Table, Editor, Dock, A11y)  |
+-----------------------------------------------------------------------+
|  GPUI App / Window / 3-Phase Pipeline / Animations / Coalescing Events|
+--------------------+---------------------+----------------------------+
| Reactive DAG &     | SoA Layout Engine   | Text Engine (Piece Table,  |
| Generational Ents  | (Flex/Grid/Dirty)   | HarfBuzz/FreeType/FriBidi) |
+--------------------+---------------------+----------------------------+
|  Scene / Batcher / Dirty Rects / Spatial Hitbox Grid Index            |
+------------------------------------+----------------------------------+
|  Renderer: 2-Pass CSR Tile SIMD SW |  Vulkan Runtime ICD Probe        |
+------------------------------------+----------------------------------+
|  Platform Bridge (Headless / X11) & Bounded Thread-Pool Scheduler     |
+-----------------------------------------------------------------------+
|  Core: C23 Allocators, SlotMap, SwissMap, Fenwick, SPSC/MPSC, SIMD    |
+-----------------------------------------------------------------------+
```
