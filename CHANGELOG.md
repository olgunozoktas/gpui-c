# Changelog

## [0.1.0] - 2026-12-28

### Added
- Complete ISO C23 GUI framework (`libgpui_c.a` / `libgpui_c.so.0.1.0`) with 17 public headers (`include/gpui/*.h`) and 32 C23 implementation modules (`src/`).
- Allocators: POSIX `mmap`/`mprotect` Arena, Double-Buffered Frame Arena, Power-of-Two `stride_shift` Slab, Debug Tracking/Budget Allocator, String Interner.
- Generational 64-bit Handles & SlotMap with permanent retirement at `GPUI_HANDLE_MAX_GEN`.
- Collections: SwissMap, SparseSet, Fenwick Tree, Cache-Line Padded SPSC & Vyukov MPSC lock-free queues.
- Runtime-dispatched x86_64 SIMD kernels (`Scalar`, `SSE4.2`, `AVX2+FMA`, `AVX-512F/BW/VL`) with CPUID/XGETBV verification.
- Generational Entity Store & Acyclic Reactive Dependency Graph (`epoch` multi-window invalidation + re-entrancy protection).
- Data-Oriented SoA Flexbox & Grid Layout Engine with dirty subtree pruning and constraint memoization.
- HarfBuzz + FreeType2 + FriBidi + Fontconfig Text Engine, shelf-packed A8 Glyph Atlas, and borrow-free SWAR Piece Table.
- Command-buffered Scene, 32-level scissor stack, spatial hitbox index, 2-pass CSR Tile-Based SIMD Software Renderer, dynamic `libvulkan.so.1` runtime probe, PNG golden export.
- Coalescing Event Queue, Keymap, Animation Easing/Spring Physics, Bounded Worker Thread Pool (`CLOCK_MONOTONIC` idle sleep), Headless & X11 Platform Bridges.
- GPUI-Kit C Components: Light/Dark Theme, A11y Tree, Button, Checkbox, Switch, Slider, Progress, Badge, Tabs, Accordion, Dialog Overlay, Toast, 1M-item VirtualList, DataTable, CodeEditor, Dock.
- 11 CTest suites, 6 TLA+/TLC formal models, CBMC harness, 6 statistical benchmarks, compiler/PGO matrix script, 3 example apps, and GitHub Actions CI.

### Fixed & Optimized (Post-Audit Remediation)
- **OPT-01**: Implemented 2-pass CSR per-tile command binning in `sw_renderer.c` (**3.40×** speedup on 1080p 1K quads, **4.19×** speedup on 1080p 10K quads).
- **OPT-02**: Replaced scalar bit-unpack loops in SSE4.2/AVX2 `hit_test_rects_soa` with in-register SIMD mask packing (**1.61×–1.77×** speedup, fixing 40% baseline regression).
- **OPT-03**: Replaced 64-bit `divq` in `gpui_slab_free` with power-of-two `stride_shift` (**1.73×** speedup).
- **OPT-04**: Removed redundant Flex Pass 2 & hoisted `1.0f / total_grow` in `layout_engine.c`; fixed `GPUI_DISPLAY_NONE` slot handling in both Flex and Grid.
- **Safety**: Fixed borrow-propagation bug in SWAR `count_newlines`, OOM-atomic `gpui_renderer_resize`, C++20 header compatibility, `-fPIE` leakage on shared objects, arena alignment >64B, scheduler `CLOCK_MONOTONIC` & shutdown cancellation, multi-window reactive invalidation, UTF-8 codepoint backspace, and TLA+ non-vacuous temporal properties.
