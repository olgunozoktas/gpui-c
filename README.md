# GPUI-C

**GPUI-C** is a high-performance, data-oriented, cross-platform native GUI framework written in **ISO C23**, clean-room redesigned after [Zed GPUI](https://github.com/zed-industries/gpui) and [GPUI-Kit](https://github.com/longbridge/gpui-kit).

## Highlights

- **Pure ISO C23 Core & Stable C ABI**: Warning-free (`-Werror`) under GCC 13 and Clang 18, C++20 header-compatible (`g++ -std=c++20 -Wall -Wextra -Werror` verified), `-fvisibility=hidden` with explicit `GPUI_API` exports.
- **Zero Steady-State Heap Allocations**: Double-buffered virtual-memory frame arenas (`gpui_frame_arena_t`), power-of-two `stride_shift` slab allocator (`2.39×` faster than glibc `malloc`/`free`), and `gpui_debug_allocator_t` asserting `0` steady-state heap allocations per frame in E2E tests.
- **Runtime-Dispatched SIMD**: Isolated per-ISA translation units (`Scalar`, `SSE4.2`, `AVX2+FMA`, `AVX-512F/BW/VL`) with safe CPUID/XGETBV dispatch (`13.1×` speedup on 1080p alpha blend, `29.4×` speedup on 1 MB UTF-8 validation, vectorized in-register mask packing on 100K SoA hit-testing).
- **SoA Incremental Layout Engine**: Flexbox + Grid with dirty subtree pruning and constraint memoization (**100,000 nodes full: 1.58 ms**, **1-node incremental edit: 10.6 µs** — 149× faster).
- **Typographically Accurate Text & Large-File Buffer**: HarfBuzz shaping + FreeType2 rasterization + FriBidi BiDi + Fontconfig + shelf-packed A8 Glyph Atlas (`0.12 µs` cache HIT) + borrow-free SWAR Piece Table (**1,000,000-line edit median: 0.08 µs**).
- **Tile-Based 2-Pass CSR SIMD Software Renderer**: 64×64 tiles with 2-pass CSR command binning (**1080p 1K quads full redraw: 2.00 ms median / 2.38 ms P99 — under 360 Hz 2.78 ms budget**; **dirty 128×128 redraw: 77.9 µs**), anti-aliased SDF rounded rects/shadows, strict device-loss recovery, and PNG golden export.
- **GPUI-Kit C Components**: Dark/Light semantic theme, Button, Checkbox, Switch, Slider, Progress, Badge, Tabs, Accordion, Dialog Overlay, Toast, Accessibility Tree, Binary-Split Dock, Piece-Table CodeEditor, DataTable, and **1,000,000-item variable-height VirtualList** (`0.83 µs` scroll via Fenwick tree).
- **Formally Modeled & Sanitizer-Verified**: 6/6 TLA+/TLC specs passing (2 real counterexamples caught & fixed), 63/63 CBMC properties verified, 11/11 CTest passing across GCC 13, Clang 18 ThinLTO, Hardened, GCC/Clang ASan+UBSan, TSan, Valgrind Memcheck, and Cppcheck.

## Quick Start

```bash
# Configure & build Release (GCC 13 + Ninja)
cmake --preset release
cmake --build build/release -j$(nproc)

# Run all 11 test suites
ctest --test-dir build/release --output-on-failure

# Run example applications
./build/release/dashboard_app /tmp/dashboard.png
./build/release/code_editor_demo
./build/release/stress_100k

# Run benchmarks
./build/release/bench_allocators
./build/release/bench_simd
./build/release/bench_layout
./build/release/bench_text
./build/release/bench_renderer
./build/release/bench_virtual_list

# Run Head-to-Head GPUI-C (ISO C23) vs. Zed GPUI / Rust (rustc) Benchmarks
./benchmarks/compare_gpui_rust/run_compare.sh

# Build Standalone WebAssembly (ZERO Node.js, ZERO npm, ZERO Emscripten — clang + lld only)
./scripts/build_wasm.sh
# Outputs: wasm/dist/gpui-c-scalar.wasm (111 KB), wasm/dist/gpui-c-simd128.wasm (119 KB), wasm/dist/gpui-c.js

# Build Single-File Offline Documentation + Live Embedded WASM Playground
python3 scripts/bundle_docs_standalone.py docs/site/gpui-c-docs-standalone.html
```

## Documentation Index

| Document | Contents |
|---|---|
| `ARCHITECTURE.md` | Layered architecture and subsystem contracts |
| `FEATURE_PARITY.md` | Honest GPUI & GPUI-Kit parity tracking (`[x]`/`[~]`/`[ ]`) |
| `API.md` / `ABI.md` | Public C23 API headers & binary compatibility guarantees |
| `MEMORY_MODEL.md` / `OWNERSHIP.md` | Allocators, lifetimes, generational handle protocol |
| `THREADING.md` | Lock-free SPSC/MPSC memory ordering & scheduler idle sleep |
| `RENDERING.md` | Scene batching, 2-pass CSR tile SIMD renderer, Vulkan probe status |
| `PERFORMANCE.md` / `BENCHMARKS.md` / `OPTIMIZATIONS.md` | Frame budgets, full percentiles, compiler/PGO matrix, BEFORE/AFTER A/B log |
| `SECURITY.md` / `TESTING.md` | Hardening flags, sanitizer/Valgrind/Cppcheck matrix, unrun tests |
| `FORMAL_VERIFICATION.md` / `ANTT_RESULTS.md` | TLA+/TLC, CBMC scopes/bounds, honest AnTT HTTP 403 block status |
| `ROADMAP.md` / `PROGRESS.md` / `KNOWN_ISSUES.md` / `CHANGELOG.md` | Milestones, status, known limitations, release log |
| `DEPENDENCIES.md` / `LICENSES.md` / `docs/adr/README.md` | Dependency pinning, licenses, Architecture Decision Records |

## License

Apache License 2.0 (`LICENSE`).
