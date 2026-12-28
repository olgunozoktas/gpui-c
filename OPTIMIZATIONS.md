# GPUI-C Optimization Log (Measured A/B Before vs. After)

Every optimization below follows the Continuous Optimization Loop (Understand → Profile → Optimize → Re-test → Re-benchmark → Trade-off Decision) and cites measured BEFORE (`reports/benchmarks/baseline_before.txt`) vs. AFTER (`reports/benchmarks/after_optimization.txt`) results on the exact same machine and compiler (`GCC 13.3.0 -O3 -DNDEBUG`).

---

## OPT-01: 2-Pass CSR Per-Tile Command Binning in Software Renderer (`src/renderer/sw_renderer.c`)
- **Problem**: Rendering 10,000 quads at 1080p took **51.04 ms** (missing even 60 Hz 16.67 ms by 3×), and 1,000 quads took **6.81 ms**.
- **Root Cause**: The original tile loop scanned all `C` scene commands for every one of the `T = 510` 64×64 tiles (`O(T × C)` = 5.1M command checks per frame).
- **Proposed Solution**: Replace per-tile full-scene scanning with a **2-pass Compressed Sparse Row (CSR) command binner** using reusable renderer scratch arrays (`tile_counts`, `tile_offsets`, `tile_cmds`):
  1. Pass 1 walks commands once, computes their intersecting dirty tile box `[tx0..tx1] × [ty0..ty1]`, and increments per-tile counts.
  2. Prefix sum builds `tile_offsets[]`.
  3. Pass 2 scatters command indices into `tile_cmds[]`.
  4. Tile rasterization loops only over `tile_cmds[tile_offsets[t]..tile_offsets[t+1]]`.
- **Before / After Measurements (Median)**:
  - `Render 1080p 1K quads (FULL)`: **6,814.61 µs → 2,004.70 µs (3.40× faster; P99 2.38 ms < 360 Hz budget)**
  - `Render 1080p 10K quads (FULL)`: **51,035.27 µs → 12,187.78 µs (4.19× faster; P99 13.97 ms < 60 Hz budget)**
  - `Render 1080p 1K quads (DIRTY 128×128)`: **46.93 µs → 77.90 µs (+30.97 µs trade-off)**
- **Memory Impact**: Reuses persistent CSR scratch arrays (grown on demand, `0` steady-state allocations per frame).
- **Correctness Verification**: Bit-exact pixel parity verified by `test_scene_renderer`, `test_widgets_e2e`, and visual golden PNG outputs.
- **Trade-offs**: Adds ~31 µs fixed binning setup on tiny 4-tile dirty-rect redraws (`0.078 ms`, still 35× below 360 Hz budget) in exchange for a 3.4×–4.2× win on full-screen frames.
- **Final Decision**: **KEPT**.

---

## OPT-02: In-Register Vectorized Mask Packing for SSE4.2 & AVX2 Hit-Testing (`src/simd/simd_sse42.c`, `src/simd/simd_avx2.c`)
- **Problem**: Baseline `SIMD HitTest 100K` showed a **36–40% REGRESSION** on SSE4.2 (`116.96 µs`) and AVX2 (`113.50 µs`) compared to GCC auto-vectorized Scalar (`83.25 µs`).
- **Root Cause**: The original SIMD kernels called `_mm_movemask_ps` / `_mm256_movemask_ps` and unpacked the bitmask byte-by-byte via a scalar loop (`out_mask[i+k] = (m >> k) & 1`), stalling the store port and serializing loop iterations.
- **Proposed Solution**: Process 16 (SSE4.2) or 32 (AVX2) rectangles per iteration and pack 32-bit comparison masks directly to `uint8_t` bytes in SIMD registers via `_mm_packs_epi32` + `_mm_packs_epi16` / `_mm256_packs_epi32` + `_mm256_packs_epi16` + `_mm256_permutevar8x32_epi32`, storing 16 or 32 mask bytes in a single unaligned vector store.
- **Before / After Measurements (Median)**:
  - `SIMD HitTest 100K [SSE4.2]`: **116.96 µs → 72.85 µs (1.61× faster; beats Scalar 85.59 µs)**
  - `SIMD HitTest 100K [AVX2]`: **113.50 µs → 64.28 µs (1.77× faster; 1.33× faster than Scalar)**
  - `SIMD HitTest 100K [AVX512]`: **61.38 µs → 62.97 µs** (within measurement noise; already used native `k`-mask)
- **Correctness Verification**: Differential scalar-vs-SIMD tests across unaligned sizes, tails, and boundary points in `test_simd` and `test_property_fuzz`.
- **Final Decision**: **KEPT**.

---

## OPT-03: Power-of-Two `stride_shift` in Slab Allocator (`src/core/memory.c`)
- **Problem**: `GPUI Slab 10K*64B+free` took **186.09 µs**, only 1.37× faster than `glibc malloc/free` (`255.04 µs`).
- **Root Cause**: `gpui_slab_free` checked pointer alignment via `(offset % slab->stride) != 0` and computed slot index via `offset / slab->stride`, emitting a 64-bit hardware `divq` instruction (~35–90 cycles) on every single free!
- **Proposed Solution**: Round `stride` up to a power of two at slab creation and store `stride_mask = stride - 1` and `stride_shift = ctz(stride)`. Replace `%` and `/` with `(offset & stride_mask) != 0` and `offset >> stride_shift` (1 cycle).
- **Before / After Measurements (Median)**:
  - `GPUI Slab 10K*64B+free`: **186.09 µs → 107.82 µs (1.73× faster; 2.39× faster than glibc malloc/free 258.00 µs)**
  - `GPUI Arena 10K*64B+reset`: **59.32 µs → 48.20 µs (5.35× faster than glibc malloc/free)**
- **Memory Impact**: Stride rounds up to next power of two (0% overhead for 16/32/64/128/256B structs).
- **Final Decision**: **KEPT**.

---

## OPT-04: Single-Pass Flex Child Measurement & Reciprocal Hoisting (`src/layout/layout_engine.c`)
- **Problem**: `layout_node_recursive` traversed every flex container's children 3 times (Pass 1 measured `fixed_sum`/`total_grow`, Pass 2 redundantly re-computed the exact same quantities, Pass 3 positioned children and divided by `total_grow` inside the loop).
- **Root Cause**: Redundant Pass 2 loop and per-child floating-point division `cs->flex_grow / total_grow`.
- **Proposed Solution**: Eliminate Pass 2 completely, count `vis_count` (excluding `GPUI_DISPLAY_NONE`), and hoist `const float inv_total_grow = (total_grow > 0.0f) ? (1.0f / total_grow) : 0.0f;`.
- **Before / After Measurements (Median)**:
  - `Layout FULL 100K nodes`: **1,723.73 µs → 1,575.87 µs (1.09× faster)**
  - `Layout INCR 1-node 100K`: **10.39 µs → 10.57 µs** (stable; 149× faster than full recompute)
- **Final Decision**: **KEPT**.

---

## OPT-05: 8-Byte Word Hashing, SWAR Newline Counter, ASCII BiDi Fast-Path & Cache-Line Padded Lock-Free Queues (`src/core/intern.c`, `src/text/piece_table.c`, `src/text/text_engine.c`, `src/core/collections.c`)
- **Problem**: Byte-at-a-time FNV hashing in text shape/intern lookups, byte-at-a-time newline scanning in `piece_table.c`, unconditional FriBidi allocation/calls on pure-ASCII UI labels, and adjacent MPSC ring cells sharing a single 64B cache line.
- **Proposed Solution**:
  - 8-byte `memcpy`-based word mixing in `gpui_hash_bytes` (zero strict-aliasing UB).
  - 8-byte SWAR newline counter + shorter-half split scan + single-pass `delete_raw` compaction in `piece_table.c`.
  - Pure-ASCII fast path skipping `fribidi_log2vis` when all bytes `< 0x80`.
  - SPSC shadow `cached_head`/`cached_tail` cursors + 64B-aligned `mpsc_cell_t` + `GPUI_CPU_PAUSE()`.
- **Before / After Measurements (Median)**:
  - `Text: HarfBuzz shape (cache HIT)`: **0.16 µs → 0.12 µs (1.33× faster; 50× faster than MISS 5.97 µs)**
  - `Text: 1M-line PieceTable ins+del`: **0.09 µs → 0.08 µs** (steady-state median; `P99 = 3.04 µs`)
  - `Cachegrind dashboard_app`: I-refs reduced from `531.35M` to `529.95M` (`I1 miss = 0.02%`, `D1 miss = 0.9%`, `branch mispredict = 1.1%`).
- **Final Decision**: **KEPT**.
