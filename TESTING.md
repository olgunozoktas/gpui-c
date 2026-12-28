# GPUI-C Testing & Quality Assurance Strategy

## 1. Automated Test Suites (11 CTest Executables)

| # | Test Binary | Categories Covered |
|---|---|---|
| 1 | `test_memory` | Arena, double-buffered frame arena, slab alloc/free, debug allocator budget/OOM fault injection, string interner |
| 2 | `test_handle_tla_conformance` | Model-based conformance tests mirroring `GenerationalHandle.tla` (pack/unpack, stale rejection, retirement at `MAX_GEN`) |
| 3 | `test_collections` | SwissMap, SparseSet, Fenwick Tree prefix/lower-bound, SPSC & MPSC queues |
| 4 | `test_simd` | Differential Scalar vs. SSE4.2 vs. AVX2 vs. AVX-512 equivalence for alpha blend, hit-testing, rect intersect, 4×4 matrix, UTF-8 |
| 5 | `test_reactive` | Generational entity store + type safety, reactive DAG cycle rejection, topological flush, clean-node skip |
| 6 | `test_layout` | SoA Flex layout, constraint memoization, incremental single-node dirty pruning on 10K-node tree |
| 7 | `test_text` | Piece Table insert/delete/undo/redo, HarfBuzz shaping, FreeType glyph atlas rasterization, FriBidi RTL |
| 8 | `test_scene_renderer` | Scissor clip stack, viewport culling, spatial hitbox Z-order, CSR tile rendering, golden PNG export, device-loss recovery |
| 9 | `test_concurrency` | Multi-threaded SPSC (500K items), 4-producer MPSC, scheduler task cancellation, idle sleep & shutdown |
| 10 | `test_widgets_e2e` | End-to-end GPUI-Kit dashboard, **0 steady-state heap allocs** check, idle frame skip, A11y tree, coalescing events & keymap, animations/springs & NaN guards, Grid + `DISPLAY_NONE`, UTF-8 backspace, VirtualList scroll re-clamp, non-ASCII SIMD UTF-8, multi-window reactive epoch |
| 11 | `test_property_fuzz` | Seeded PRNG property-based & fuzz tests for Piece Table, SwissMap, Fenwick Tree, SIMD differential equivalence (`seed` printed on failure) |

## 2. Executed Verification Matrix (All Passed: 11/11)

| Configuration | Compiler / Tool | Result | Log File |
|---|---|---|---|
| `release` | GCC 13.3.0 `-O3 -Werror` | **11/11 PASS** | `reports/sanitizers/build_test_matrix.log` |
| `clang-release` | Clang 18.1.3 `-O3 -flto=thin -Werror` | **11/11 PASS** | `reports/sanitizers/build_test_matrix.log` |
| `release-hardened` | GCC 13.3.0 `-O3 -flto` + StackProtector/FORTIFY=3/CET/RELRO | **11/11 PASS** | `reports/sanitizers/build_test_matrix.log` |
| `asan-ubsan` | GCC 13.3.0 ASan + UBSan + LSan | **11/11 PASS (0 leaks)** | `reports/sanitizers/build_test_matrix.log` |
| `clang-asan-ubsan` | Clang 18.1.3 ASan + UBSan | **11/11 PASS** | `reports/sanitizers/build_test_matrix.log` |
| `tsan` | GCC 13.3.0 ThreadSanitizer | **11/11 PASS (0 races)** | `reports/sanitizers/build_test_matrix.log` |
| Valgrind Memcheck | Valgrind 3.22.0 (`--fair-sched=yes --leak-check=full`) | **11/11 PASS (0 errors)** | `reports/sanitizers/valgrind_memcheck.log` |
| C++20 Header Check | `g++ -std=c++20 -Wall -Wextra -Werror` | **PASS** | Verified directly in shell & CI |
| Cppcheck | `cppcheck -Dnullptr=NULL` | **0 errors/warnings (32/32 files)** | `reports/sanitizers/cppcheck.log` |
| Golden Visual Output | `dashboard_app` (1280×720) & `test_widgets_e2e` (800×600) | Visually inspected & verified | `reports/golden/*.png` |

## 3. Independent Multi-Agent Validation
Per Section 17, five independent read-only validation agents inspected the codebase with clean isolated contexts (synthesized in `reports/agents/multi_agent_audit.md`), followed by a sixth independent verification agent re-auditing every remediation fix.

## 4. Tests NOT RUN (Environment Constraints)
- **Physical X11 / Wayland / macOS / Windows / ARM64 / WASM interactive window tests**: Not run (headless Linux x86_64 VM without display server or cross-OS SDKs).
- **Physical GPU Vulkan rendering & multi-monitor / 4K-8K 240–360 Hz display latency**: Not run (no physical GPU or display hardware in VM; Vulkan draw pipeline is planned).
- **Multi-hour soak tests & automated mutation testing (`mull`/`mutmut`)**: Not run in this session (documented in `ROADMAP.md`).
- **AnTT / `antt-polyglot` audit**: Not run (HTTP 403 private repo; see `ANTT_RESULTS.md`).
