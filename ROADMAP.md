# GPUI-C Roadmap

## Completed — v0.1.0 Foundation & Verified Vertical Slice
- [x] Pure ISO C23 build system (CMake 3.28+, Ninja, 18 Presets, pkg-config, CMake package config, GitHub Actions CI)
- [x] Core allocators (POSIX `mmap`/`mprotect` Arena, Double-Buffered Frame Arena, Power-of-Two `stride_shift` Slab, Debug Budget/Leak Allocator, Interner)
- [x] Generational Handle & SlotMap with permanent retirement at `MAX_GEN` (TLA+ & CBMC verified)
- [x] Data structures: SwissMap, SparseSet, Fenwick Tree, Cache-Line Padded SPSC & Vyukov MPSC queues
- [x] Runtime-dispatched x86_64 SIMD (`Scalar`, `SSE4.2`, `AVX2+FMA`, `AVX-512F/BW/VL`) with in-register mask packing & resumable non-ASCII UTF-8
- [x] Generational Entity Store + Acyclic Reactive DAG (re-entrancy guard, multi-window epoch, TLA+ verified)
- [x] Data-Oriented SoA Flexbox & Grid Layout Engine (dirty subtree pruning, constraint memoization, `DISPLAY_NONE`)
- [x] HarfBuzz + FreeType2 + FriBidi + Fontconfig Text Engine + Shelf-Packed Glyph Atlas + Borrow-Free SWAR Piece Table
- [x] Scene Batcher, Scissor Clipping, Spatial Hitbox Index, 2-Pass CSR Tile-Based SIMD Software Renderer, Vulkan Runtime Probe, PNG Golden Export
- [x] Bounded Worker Thread Pool (`CLOCK_MONOTONIC` idle sleep, cancellation, graceful shutdown), Headless & Linux X11 Platform Bridges
- [x] GPUI-Kit C Component System (Theme, A11y, Button, Checkbox, Switch, Slider, Progress, Badge, Tabs, Accordion, Dialog, Toast, 1M-item VirtualList, DataTable, CodeEditor, Dock)
- [x] 5-Agent Clean-Context Independent Audit + 6th Post-Remediation Verification Agent + BEFORE/AFTER A/B Benchmarks + PGO+LTO Matrix

## Planned — v0.2.0 GPU Rendering & Cross-Platform Bridges
- [ ] Full Vulkan 1.3 GPU command-buffer draw pipeline (instanced quad/shadow/glyph pipelines, persistent staging rings, bindless/descriptor caching, swapchain presentation)
- [ ] Native Linux Wayland (`wayland-client` + `xkbcommon` + fractional scaling) platform bridge
- [ ] macOS Metal / AppKit & Windows Direct3D 12 / Win32 platform bridges (on native host SDKs)
- [ ] ARM64 NEON (`simd_neon.c`) & WebAssembly SIMD128 (`simd_wasm.c`) kernels verified on target architectures
- [ ] Balanced tree Piece Table index (eliminating the rare ~2.9 ms initial split tail on 1M-line buffers)

## Planned — v0.3.0 Rich Widgets & Extended Verification
- [ ] Full GPUI-Kit widget parity: RadioGroup, Popover, Tooltip, TreeView, DataTable column sorting, IME composition, multi-cursor editor selection, vector `Path` & `PolychromeSprite` rendering
- [ ] Multi-hour soak tests, automated mutation testing (`mull`), hardware PMU (`perf stat`) & physical 120–360 Hz display latency benchmarks
- [ ] AnTT / `antt-polyglot` CI gate execution once `olgunozoktas/antt-polyglot` access is attached
