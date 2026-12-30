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

---

## OPT-06: Persistent POSIX Tile-Row Parallel Software Rasterizer (`src/renderer/sw_renderer.c`)
- **Problem**: On multi-core CPUs, full-screen software rasterization (`1080p 1K quads` at `7.97 ms` median and `1080p 10K quads` at `29.68 ms` median on `8855ac2`) ran single-threaded, missing the 240 Hz (`4.17 ms`) budget for 1K quads and missing the 60 Hz (`16.67 ms`) budget for 10K quads.
- **Root Cause**: After the O(T + C) CSR tile-binning pass produces disjoint per-tile command slices and each 64×64 tile writes exclusively to its own framebuffer rows, tile rasterization is embarrassingly data-parallel across tile rows (`ty = 0..tiles_y-1`) with zero pixel overlap.
- **Proposed Solution**:
  - Maintain up to `MAX_SW_WORKERS = 3` persistent POSIX worker threads (plus the calling thread = up to 4 concurrent tile-row rasterizers) inside `gpui_renderer_t`, guarded by `#if !defined(__wasm__) && !defined(GPUI_WEB_BUILD) && !defined(GPUI_WEB) && !defined(_WIN32)` so freestanding WASM and Win32 builds stay single-threaded with zero overhead.
  - Dynamically load-balance tile rows via an `alignas(64)` `atomic_uint next_tile_row` cursor (`memory_order_relaxed` fetch-add; release/acquire fenced via the worker pool mutex/condvar barrier).
  - Accumulate per-worker telemetry in `alignas(64)` `sw_worker_stats_t` slots to eliminate false sharing.
  - Keep a **zero-wakeup inline fast-path** when `dirty_tile_rows <= 2` or total work is small (`< 4` dirty tiles or `< 32` total binned commands) so small dirty-rect redraws pay zero synchronization cost.
- **Before / After Measurements (Matched A/B on `8855ac2`, GCC 13.3.0 `-O3 -DNDEBUG`, 4-vCPU Xeon AVX-512)**:
  - `Render 1080p 1K quads (FULL)`: **7,970.51 µs → 3,952.36 µs median (2.02× faster; min 3,794.69 → 1,167.56 µs, 3.25×; now under 240 Hz budget)**
  - `Render 1080p 10K quads (FULL)`: **29,679.62 µs → 15,463.32 µs median (1.92× faster; min 22,572.01 → 6,373.12 µs, 3.54×; now under 60 Hz budget)**
  - `Render 1080p 1K quads (DIRTY 128×128)`: **89.53 µs → 90.97 µs median** (zero-wakeup inline path; 30× below 360 Hz budget)
  - `Render 4K 1K quads (DIRTY 128×128)`: **91.06 µs → 92.40 µs median** (`P99 144.80 µs`)
- **Correctness & Safety Verification**:
  - `19/19` Release CTest PASS, `19/19` **ThreadSanitizer (TSan)** PASS (`0` data races), `19/19` **ASan+UBSan** PASS (`0` leaks/UB), `19/19` **Clang 18** PASS, `19/19` **Release-Hardened** PASS, `20/20` **Release-GSAP** PASS, and Node-free **WASM Scalar + SIMD128** (`./scripts/build_wasm.sh`) PASS with zero warnings.
- **Trade-offs**: Adds 3 sleeping worker threads per `gpui_renderer_t` on POSIX hosts (zero CPU while idle on `pthread_cond_wait`); cleanly torn down in `gpui_renderer_destroy`.
- **Final Decision**: **KEPT**.

---

## OPT-07: Packed 16-Byte `layout_cache_t` + Contiguous-Leaf Streaming Fast Path (`src/layout/layout_engine.c`)
- **Problem**: While incremental/fixed-main resizes pruned in `6 µs`, a **true full 100,201-node flex-grow recompute** (where every single node recalculates geometry with `0` cache hits) took **7,112.08 µs** median — trailing Rust's AoS reference (`906.30 µs`) due to cache-line scatter across 4 separate `cached_*` float arrays (`4 × 400 KB`), linked-list `next_sibling` pointer chasing, per-leaf `e->stats` memory updates, and read-modify-write cache checks even when every child's cross axis was guaranteed stale.
- **Proposed Solution**:
  - Pack `cached_avail_w`, `cached_avail_h`, `cached_ox`, and `cached_oy` into a single 16-byte `layout_cache_t` struct (`static_assert(sizeof == 16)`, 4 nodes per 64B cache line -> 4× fewer cache misses and TLB streams).
  - Track a 1-bit topology invariant `HOT_FLAG_CONTIG_LEAVES` in `layout_hot_t.hflags` (maintained in `O(1)` inside `gpui_layout_add_node` and preserved across `gpui_layout_set_style`): guarantees a container's children are strictly leaf nodes at contiguous IDs `[first_child .. first_child + n_children - 1]`.
  - When `HOT_FLAG_CONTIG_LEAVES` holds and no child has `DISPLAY_NONE` or `HAS_EXTRAS`, execute a pointer-chase-free `GPUI_RESTRICT` sequential streaming loop with register-hoisted stats; when the container's cross axis changed cleanly with no fixed-cross children, skip redundant per-leaf `cache[]` reads and bulk-stamp `flags[]` via `memset`.
- **Before / After Measurements (GCC 13.3.0 `-O3 -DNDEBUG`, 4-vCPU Xeon AVX-512)**:
  - `REAL FULL 100K flex-grow (100,201 computed, 0 hits)`: **7,112.08 µs → 758.44 µs median (9.38× faster; beats Rust AoS 906.30 µs by 1.20× — achieving a 9/9 sweep vs. Rust/Zed GPUI)**
  - `Layout INCR 1-node 100K`: **7.19 µs → 6.65 µs median** (`5.84 µs` best)
  - `Layout FULL 100K (fixed-main prune)`: **6.43 µs median** (unchanged O(groups) pruning)
- **Correctness Verification**: Differential test `test_contiguous_vs_interleaved_differential` in `tests/test_layout.c` proves bit-exact geometry & computed-node parity against an interleaved non-contiguous tree across resizes and late grandchild insertion; verified under Release, ASan+UBSan, TSan, Clang 18, Hardened, GSAP, and Node-free WASM.
- **Final Decision**: **KEPT**.


---

## OPT-08: Exact Division-Free `div255_exact` + Row-Hoisted SDF `sqrtf` Bypass + `gpui_sb_lit` Compile-Time Literal Safety (`src/renderer/sw_renderer.c`, `include/gpui/strbuf.h`)
- **Problem**:
  1. On rounded/bordered quads and soft shadows, `scale_rgba_alpha` performed 4 integer divisions (`/ 255U`) per anti-aliased edge pixel, and `rounded_rect_sdf` recomputed row-invariant `qy = |py - cy| - (hy - r)` and executed `sqrtf(mx*mx + my*my)` on every straight border/shadow edge pixel even when `mx == 0` or `my == 0`.
  2. `gpui_sb_lit(sb, lit)` evaluated `sizeof(lit) - 1U`, which silently compiled when handed a pointer or ternary expression (`cond ? "PASS" : "REVISE"` -> `sizeof(const char *) - 1 = 7` bytes, copying embedded NULs).
- **Proposed Solution**:
  - Replace `/ 255U` in `scale_rgba_alpha` with `div255_exact(x) = ((x + 128U) + ((x + 128U) >> 8U)) >> 8U` (exhaustively verified **0 / 65,536 mismatches** vs `(a*b + 127U) / 255U` across all `uint8_t × uint8_t` pairs).
  - Introduce `rounded_rect_sdf_row` hoisting `hx_r`, `hy_r`, `qy`, `my`, and `my2` out of horizontal `x` loops in both `rasterize_quad_tile` and `rasterize_shadow_tile`, bypassing `sqrtf` completely on all straight horizontal/vertical border edges (`qx <= 0 || qy <= 0`), and adding a pre-multiplied full-coverage fast path (`d <= -0.5f`) in `quad_sdf_color_fast`.
  - Harden `#define gpui_sb_lit(sb, lit)` via `"" lit` string-literal concatenation so passing any non-literal expression is a hard compile-time error.
- **Before / After Measurements (GCC 13.3.0 `-O3 -DNDEBUG`, 4-vCPU Xeon AVX-512, `bench_renderer`)**:
  - `Render 1080p 1K quads (FULL)`: **3,968.41–3,986.85 µs → 2,791.47–3,577.80 µs median (1.11×–1.42× faster; min 1,274.98 → 1,178.60 µs)**
  - `Render 1080p 10K quads (FULL)`: **min 6,122.85 → 5,441.63 µs (1.13× faster)**
  - `Render 4K 1K quads (DIRTY 128×128)`: **min 91.49 → 88.18 µs**
- **Correctness & Safety Verification**:
  - `19/19` Release, `19/19` ASan+UBSan (`0` leaks/UB), `19/19` TSan (`0` races), `19/19` Clang 18 (`-std=c23 -Werror -flto=thin`, also fixing 3 implicit `-Wdouble-promotion` macro casts in `test_control_contrast.c` & `test_widgets_e2e.c`), `19/19` Release-Hardened, `20/20` Release-GSAP, and Node-free WASM Scalar + SIMD128 all PASS with zero warnings.
- **Final Decision**: **KEPT**.

---

## OPT-09: Hoisted Atlas Clamping + Bit-Exact 2-Lane SWAR Glyph Blending (`src/renderer/sw_renderer.c`)
- **Problem**: Rendering a dense 1080p code-editor text screen (`12,000` anti-aliased `12×18` mono sprites in `benchmarks/bench_renderer.c`) took **19.36–20.18 ms median** (opaque text) and **24.43–24.47 ms median** (translucent text) — missing the 60 Hz (`16.67 ms`) budget on software rendering.
- **Root Cause**: `rasterize_sprite_tile` performed per-pixel atlas bounds checks (`if (ay >= atlas_h)` / `if (ax >= atlas_w)`), unpacked `sp->color_rgba` twice per pixel inside `scale_rgba_alpha` + `blend_pixel_premul`, computed `div255_exact(255 * cov)` redundantly for opaque text, and executed 4 separate scalar channel blends + 4 clamping branches even on solid `cov == 255` glyph interiors.
- **Proposed Solution**:
  - Hoist `atlas_w` / `atlas_h` clamping once outside both loops with overflow-safe `int64_t` bounds, enabling linear pointer strides with zero per-pixel atlas bounds branches.
  - Add an `sa == 255` fast path with a 1-instruction solid-interior store (`cov == 255 -> dst_row[i] = color`) and hoisted `src_rb`/`src_ga` 2-lane SWAR constants (`blend_sprite_swar` / `blend_premul_swar`) computing `R+B` and `G+A` in parallel with exact `div255_exact` rounding and zero clamping branches (mathematically guaranteed `s_c + d_c <= 255` and zero inter-lane carry because `255*255 + 128 + 254 = 65,407 <= 65,535`).
  - For translucent text (`sa < 255`), hoist pre-multiplied full-coverage `full_rb`/`full_ga`/`full_inv_a` outside the loop.
- **Before / After Measurements (Matched A/B, GCC 13.3.0 `-O3 -DNDEBUG`, 4-vCPU Xeon AVX-512, 2×60 runs)**:
  - `Render 1080p 12K glyphs opaque (FULL)`: **19,359.88–20,183.92 µs → 11,318.55–11,336.14 µs median (1.71×–1.78× faster; min 12,594.63 → 4,010.91 µs, 3.14×; now solidly under 60 Hz)**
  - `Render 1080p 12K glyphs alpha (FULL)`: **24,430.43–24,465.15 µs → 11,973.06–12,232.36 µs median (2.00×–2.04× faster; min 18,555.03 → 5,382.35 µs, 3.45×; now solidly under 60 Hz)**
- **Correctness Verification**: Added bit-exact differential test `test_mono_sprite_swar_bit_exact_and_clipping` in `tests/test_scene_renderer.c` proving `0` bit mismatches across all `0..255` coverage values, opaque/translucent/low/zero alpha, multi-tile spans, and atlas-edge overshoot clamping; verified across Release, ASan+UBSan, TSan, Clang 18 (`-Werror`), Release-Hardened, Release-GSAP, and Node-free WASM Scalar + SIMD128.
- **Final Decision**: **KEPT**.

---

## OPT-10: Branchless Saturating 2-Lane SWAR Scalar Blend, 8-Byte SWAR UTF-8 ASCII Scanner & 32-Wide Chained-Mask AVX-512 HitTest (`src/simd/simd_scalar.c`, `src/simd/simd_avx512.c`)
- **Problem**:
  1. `SIMD UTF-8 1MB [Scalar]` scanned ASCII byte-by-byte (`624.78 µs` median, `1.6 GB/s`) on scalar/portable/WASM-scalar targets.
  2. `SIMD Blend 1080p [Scalar]` unpacked 4 channels and executed 4 clamping branches (`sat_add_u8`) per pixel (`14,580.34 µs` median).
  3. `SIMD HitTest 100K [AVX512]` (`73.83 µs` median) trailed `AVX2` (`64.63 µs`) due to unchained 4-way mask ANDs and 16-byte stores inside the loop.
- **Proposed Solution**:
  - Replace byte-by-byte ASCII scanning in `gpui_scalar_validate_utf8_from` with strict-aliasing-safe `memcpy` 8-byte SWAR chunks testing `(w & 0x8080808080808080ULL) == 0ULL`.
  - Replace 4-channel scalar blending in `gpui_scalar_blend_solid_rgba8` and `gpui_scalar_blend_span_rgba8` with branchless saturating 2-lane SWAR (`swar_sat_add_pairs` + `swar_blend_premul_pixel`), handling `R+B` and `G+A` in parallel with zero branches and bit-exact saturation.
  - Unroll `avx512_hit_test_rects_soa` to 32 rects/iter with chained `_mm512_mask_cmp_ps_mask` predicates, hoisted mask vectors, and single 256-bit `_mm256_maskz_mov_epi8` + `_mm256_storeu_si256` output stores.
- **Before / After Measurements (Matched A/B, GCC 13.3.0 `-O3 -DNDEBUG`, 4-vCPU Xeon AVX-512, 100 runs)**:
  - `SIMD UTF-8 1MB [Scalar]`: **624.78 µs → 73.55–73.67 µs median (8.49× faster; min 585.17 → 70.94 µs, ~13.6 GB/s portable ISO C23!)**
  - `SIMD Blend 1080p [Scalar]`: **14,580.34 µs → 7,782.72–7,783.66 µs median (1.87× faster; min 10,438.08 → 3,668.81 µs, 2.85×)**
  - `SIMD HitTest 100K [AVX512]`: **73.83 µs → 63.06–67.12 µs median (1.10×–1.17× faster; beats AVX2 66.40–68.01 µs; min 59.57 µs)**
- **Correctness Verification**: Bit-exact differential parity across all 4 SIMD levels (`Scalar == SSE4.2 == AVX2 == AVX-512`) in `test_simd` and `test_property_fuzz`; verified across Release, ASan+UBSan, TSan, Clang 18 (`-Werror`), Release-Hardened, Release-GSAP, and Node-free WASM Scalar + SIMD128.
- **Final Decision**: **KEPT**.

---

## OPT-11: Bit-Exact SWAR Pixel Blending, Row-Hoisted Circular Arc Culling & Widened SIMD Interior Spans for Rounded Quads and Soft Shadows

- **Problem**: Rendering modern UI cards (`corner_radius > 0`, `border_width > 0`, `blur_radius > 0`) in `src/renderer/sw_renderer.c` took `144.9–148.3 ms` median for 1,500 shadowed 1080p cards (`bench_renderer`), ~10× slower than sharp quads.
- **Root Cause**:
  1. `blend_pixel_premul` and `scale_rgba_alpha` ran 4 scalar channel multiplies, 4 `div255_exact` calls, and 4 overflow clamp branches on every corner anti-aliasing and shadow blur pixel.
  2. `rasterize_quad_tile` and `rasterize_shadow_tile` only emitted SIMD spans across the inner flat core (`|x - cx| <= hx - rad`), leaving the entire circular corner interior (`d <= -bw - 0.5` / `d <= 0`) and middle shadow flanks (`|x - cx| <= hx`) on scalar per-pixel `sqrtf()` loops, and even invoked `sqrtf()` on completely transparent pixels outside the circular arc (`qx^2 + my^2 >= (rad + blur)^2`).
  3. `rasterize_shadow_span_scalar` re-branched on `qy <= 0` and `(color_rgba & 0x00FFFFFFU) == 0` per pixel instead of hoisting loop invariants.
- **Proposed Solution**:
  - Replace `blend_pixel_premul` and `scale_rgba_alpha` with branchless 2-lane SWAR (`swar_sat_add_pairs` + exact `RB`/`GA` `div255`) and a zero-RGB-multiply `blend_black_alpha_swar` fast path for black drop shadows.
  - Hoist circular outer-arc culling (`sqrtf(rad_out2 - my2)` / `sqrtf(max_d2 - my2)`) and inner solid-arc SIMD span widening (`sqrtf(rad_in2 - my2)` / `sqrtf(rad2 - my2)`, endpoint-verified for fractional exactness) once per row in `rasterize_quad_tile` and `rasterize_shadow_tile`, plus full card-width `[cx - hx, cx + hx]` SIMD blending in the shadow middle band (`qy <= 0`).
  - Specialize `rasterize_shadow_span_scalar` by `qy <= 0` vs `qy > 0` and `is_black` outside the inner `x` loop, with squared-radius early reject before `sqrtf()`.
- **Before / After Measurements (Matched A/B, GCC 13.3.0 `-O3 -DNDEBUG`, 4-vCPU Xeon AVX-512, 2×60 runs)**:
  - `Render 1080p 1.5K rounded+shadow (FULL)`: **144,896.42–148,256.46 µs → 75,884.26–75,893.98 µs median (1.91×–1.95× faster; min 121.90–138.63 ms → 63.87–72.03 ms, 1.91×–2.17×; P90 157.19–173.39 ms → 80.29–86.79 ms, 1.96×–2.16×)**
  - Zero steady-state heap allocations (`frame_allocs = 0`).
- **Correctness Verification**:
  - Added exhaustive pixel-for-pixel differential test `test_rounded_quad_and_shadow_bit_exact_reference` in `tests/test_scene_renderer.c` (20,480 pixels covering translucent bordered cards, opaque cover-skipped cards, black + colored soft shadows, fractional bounds, and 64px tile boundaries): **0 / 20,480 pixel mismatches**.
  - Added RFC 8259 control-byte (`0x00..0x1F`) escaping hardening to `gpui_sb_json_esc` (`src/core/strbuf.c`) with regression test in `tests/test_security_hardening.c`.
  - Verified across Release, ASan+UBSan, TSan, Clang 18 (`-Werror`), Release-Hardened, Release-GSAP, and Node-free WASM Scalar + SIMD128.
- **Final Decision**: **KEPT**.

---

## OPT-12: Bit-Exact 16-Wide Predicated AVX-512, 8-Wide AVX2 & 4-Wide WASM SIMD128 SDF Shadow and Rounded-Quad Span Rasterization

- **Problem**: Even after OPT-11 cut `Render 1080p 1.5K rounded+shadow (FULL)` from `144.9–148.3 ms` to `75.2–79.5 ms`, the remaining ~12M blur-halo and rounded-corner edge pixels per frame still ran 1 pixel at a time in scalar C (`sqrtf`, `(uint32_t)((t*t)*255.0f)`, and scalar SWAR blending). Moreover, typical UI shadow blur tails (`10–14 px`) are narrower than a 16-pixel AVX-512 register, so naive unpredicated vector loops would skip them.
- **Root Cause**: Scalar per-pixel `sqrtf()` latency and loop overhead dominated the remaining ~75 ms on shadowed rounded cards; public ABI stability prevented adding new function pointers to `gpui_simd_ops_t`.
- **Proposed Solution**:
  - Add ABI-preserving internal SIMD SDF span kernels in `src/simd/simd_internal.h` dispatched via `simd->level` with finite-float safety guards:
    - `gpui_avx512_shadow_span_rgba8` & `gpui_avx512_quad_span_rgba8` (`src/simd/simd_avx512.c`): **16-wide predicated AVX-512** (`__mmask16` lane masks handle full 16px chunks AND `<16px` blur tails in a single vector iteration, empty-chunk early skip before framebuffer loads, vectorized `_mm512_sqrt_ps`, `_mm512_maskz_cvttps_epi32`, and in-register premultiplied RGBA8 `OVER` blend).
    - `gpui_avx2_shadow_span_rgba8` (`src/simd/simd_avx2.c`): **8-wide AVX2** shadow SDF + blend with scalar tail.
    - `gpui_wasm128_shadow_span_rgba8` (`src/simd/simd_wasm.c`): **4-wide WebAssembly SIMD128** shadow SDF + blend with scalar tail.
  - Compile `simd_avx2.c` and `simd_avx512.c` with `-ffp-contract=off` (supported by both GCC and Clang) so separate `mul` + `add`/`sub` remain **100% IEEE-754 bit-exact** with the scalar software renderer (no FMA rounding drift).
- **Before / After Measurements (Matched Idle A/B, GCC 13.3.0 `-O3 -DNDEBUG`, 4-vCPU Xeon AVX-512, 2×60 runs)**:
  - `Render 1080p 1.5K rounded+shadow (FULL)`: **75,226.12–79,492.70 µs → 35,605.62–35,623.23 µs median (2.11×–2.23× faster over OPT-11; min 63.46–64.28 ms → 27.03–27.47 ms, 2.31×–2.38×; mean 75.94–78.16 ms → 36.07–36.68 ms, 2.11×–2.13×; P90 83.45–86.39 ms → 41.54–43.88 ms, 1.97×–2.01×)**
  - **Cumulative speedup vs. pre-OPT-11 baseline**: **`144.9–148.3 ms → 35.6 ms` median (`4.07×–4.16×` faster; min `4.51×` faster)** with `frame_allocs = 0` and zero public ABI changes.
- **Correctness Verification**:
  - `test_rounded_quad_and_shadow_bit_exact_reference` verifies **0 / 20,480 pixel mismatches** between AVX-512 SIMD, Scalar backend, and the independent scalar reference across black + colored shadows, translucent bordered cards, opaque cover-skipped cards, fractional coordinates, and 64px tile boundaries.
  - `test_opt11_extreme_radii_and_nan_cover` verifies fallback safety for `1e20f` overflow radii, `2^24` float32 precision absorption, and `NaN` cover bounds.
  - Verified across all 6 native presets (Release, ASan+UBSan, TSan, Clang 18 `-Werror`, Release-Hardened, Release-GSAP) and Node-free WASM Scalar + SIMD128.
- **Final Decision**: **KEPT**.

---

## OPT-13: Bit-Exact Predicated AVX-512BW, 4-Wide AVX2 & 4-Wide WASM SIMD128 2D Monochrome Glyph Blitter

- **Problem**: `rasterize_sprite_tile` blitted monochrome A8 glyph atlas rectangles one pixel at a time in scalar SWAR (`cov == 0` / `cov == 255` branches per pixel), costing **`10.26–10.84 ms` median (`5.58–6.11 ms` min)** for 12,000 opaque glyphs at 1080p and **`13.88–15.20 ms` median (`7.22–7.38 ms` min)** for 12,000 translucent glyphs.
- **Root Cause**: Per-pixel coverage branches and scalar SWAR arithmetic bottlenecked dense text rendering, while typical glyphs (`6–16 px` wide) need predicated masking so narrow rows stay vectorized with zero scalar tail.
- **Proposed Solution**:
  - Add ABI-preserving 2D monochrome sprite blitters in `src/simd/simd_internal.h` dispatched once per clipped glyph rectangle (hoisting all vector color/scale constants outside the row loop):
    - `gpui_avx512_blit_mono_sprite_rgba8` (`src/simd/simd_avx512.c`): Unified `<=16 px` single-load AVX-512BW fast path loads all row coverage bytes with one `_mm_maskz_loadu_epi8`, skips completely empty rows with zero framebuffer traffic, skips empty 8px halves independently, broadcasts `eff_a` across RGBA channels via `_mm512_permutexvar_epi16` (`vpermw`), computes bit-exact `div255` premultiplied `OVER` in 16-bit lanes, narrows with `_mm512_cvtusepi16_epi8` (`vpmovuswb`), and writes only non-zero pixels via `_mm256_mask_storeu_epi32`. Wider sprites (`>16 px`) run the same 8-wide predicated kernel across chunks.
    - `gpui_avx2_blit_mono_sprite_rgba8` (`src/simd/simd_avx2.c`): 4-wide AVX2 `i16x16` blitter with 4-byte zero-quad skip and bit-exact scalar tail.
    - `gpui_wasm128_blit_mono_sprite_rgba8` (`src/simd/simd_wasm.c`): 4-wide WebAssembly SIMD128 `i16x8` blitter with 4-byte zero-quad skip and scalar tail.
- **Before / After Measurements (Matched Idle A/B, GCC 13.3.0 `-O3 -DNDEBUG`, 4-vCPU Xeon AVX-512, 2×60 runs)**:
  - `Render 1080p 12K glyphs opaque (FULL)`: **min `5,580.58–6,110.56 µs → 2,717.06–2,766.30 µs` (`2.05×–2.21×` faster; med `10,262.33–10,839.76 µs → 7,544.37–7,610.51 µs`, `1.36×–1.42×`; mean `10,094.44–10,968.55 µs → 7,597.29–7,913.02 µs`, `1.33×–1.39×`)**
  - `Render 1080p 12K glyphs alpha (FULL)`: **min `7,218.98–7,380.84 µs → 2,882.49–3,298.07 µs` (`2.19×–2.56×` faster; med `13,883.56–15,199.02 µs → 8,399.27–11,428.39 µs`, `1.33×–1.65×`; mean `14,183.93–15,216.08 µs → 9,430.63–10,145.21 µs`, `1.50×`; P90 `18,793.93–18,823.91 µs → 12,257.17–13,870.81 µs`, `1.36×–1.53×`)**
  - Zero steady-state heap allocations (`frame_allocs = 0`) and zero public ABI changes.
- **Correctness Verification**:
  - Extended `test_mono_sprite_swar_bit_exact_and_clipping` in `tests/test_scene_renderer.c` with direct AVX-512 and AVX2 differential sweeps across every width `w ∈ [1..33]`, coverages `0..255`, empty rows, and opaque (`255`), translucent (`183`), and low-alpha (`1`) colors: **0 mismatches**.
  - Verified across Release, ASan+UBSan, TSan, Clang 18 (`-Werror`), Release-Hardened, and Node-free WASM Scalar + SIMD128.
- **Final Decision**: **KEPT**.

---

## OPT-14: 2D Vectorized Solid-Rect & Tile-Fill Blitters, Single-Pass CSR Range Cache, Dirty-Rect Binning Cull & Back-to-Front Full-Tile Opaque Occlusion

- **Problem**:
  1. `gpui_renderer_render` computed `cmd_tile_range` twice per command (Pass 1 counting + Pass 2 binning) and binned every scene command across all 510 (1080p) / 2,040 (4K) tiles even when only a small 128×128 dirty rect needed repainting (`78–81 µs`).
  2. `rasterize_quad_tile` called `simd->blend_solid_rgba8` indirectly per row for sharp quads (re-broadcasting SIMD constants and recomputing tail masks on every row), and `rasterize_tile_row` cleared tiles with a scalar loop and only fused the very first full-tile quad rather than culling occluded commands beneath a topmost full-tile opaque quad.
- **Proposed Solution**:
  - Add ABI-preserving 2D vectorized `fill_rect_rgba8` & `blend_solid_rect_rgba8` kernels for AVX-512, AVX2, and WebAssembly SIMD128 (`src/simd/simd_internal.h`), hoisting vector broadcasts and tail masks once outside the row loop with strict ISO C23 §6.5.6p9 final-row pointer-advance guards.
  - Add a reusable zero-steady-alloc `uint16_t *cmd_ranges` cache (`4 × uint16_t` per command) to `gpui_renderer_t`, computing `cmd_tile_range` once in Pass 1 and intersecting with the dirty-rect bounding tile box `[dtx0..dtx1, dty0..dty1]` so Pass 2 never recomputes bounds and dirty-rect frames skip off-region commands, tile-count clears, prefix sums, and clean tile rows in O(1).
  - Add back-to-front full-tile opaque quad occlusion culling in `rasterize_tile_row` (skipping all commands beneath a topmost opaque quad whose flat interior covers `[x0, x1) × [y0, y1)`).
  - Evaluated an adaptive parallel work gate (`total_refs >= 4096`) and **reverted it** after A/B measurement showed it regressed `1080p 1K quads (FULL)` by disabling 4-thread parallel 8 MB framebuffer clearing (`min 0.76 ms → 3.47 ms`).
- **Before / After Measurements (Matched Idle A/B, GCC 13.3.0 `-O3 -DNDEBUG`, 4-vCPU Xeon AVX-512, 2×60 runs)**:
  - `Render 1080p 1K quads (DIRTY 128x128)`: **`78.20–78.40 µs → 29.67–29.84 µs` median (`2.63×–2.64×` faster; min `75.16–75.34 µs → 29.42–29.48 µs`)**
  - `Render 4K 1K quads (DIRTY 128x128)`: **`79.23–80.84 µs → 25.69–25.76 µs` median (`3.08×–3.15×` faster; min `77.39–77.57 µs → 25.46–25.52 µs`)**
  - `Render 1080p 10K quads (FULL)`: **`min 5,307.55–5,627.52 µs → 4,170.71 µs` (`1.27×–1.35×` faster; med `11,838.07–12,139.74 µs → 11,538.06–11,546.02 µs`; P90 `17,070.36–17,666.84 µs → 15,168.87–16,133.21 µs`)**
  - `Render 1080p 12K glyphs opaque (FULL)`: **`min 2,665.36–2,700.24 µs → 2,346.14 µs`**
  - Zero steady-state heap allocations (`frame_allocs = 0`) and zero public ABI changes.
- **Correctness Verification**:
  - Added `test_opt14_rect_blit_occlusion_and_dirty_cull` in `tests/test_scene_renderer.c` covering AVX-512 & AVX2 `fill`/`blend_solid` width sweeps `w ∈ [1..33]`, opaque occlusion vs. translucent non-occlusion, disjoint/offscreen/`NaN` dirty rects, and exact `drawn + skipped == tiles_x * tiles_y` accounting: **0 mismatches**.
  - Verified across Release, ASan+UBSan, TSan, Clang 18 (`-Werror`), Release-Hardened, and Node-free WASM Scalar + SIMD128.
- **Final Decision**: **KEPT**.

---

## OPT-15: 2D Hoisted Row-Repeat SIMD Blitters, Middle-Band 1D Scanline Caching & Hot/Cold `GPUI_NOINLINE` Split

- **Problem**:
  1. In `rasterize_quad_tile` and `rasterize_shadow_tile`, every row in the middle vertical band (`qy <= -max(bw, 0.5)` for rounded quads and `qy <= 0` for shadows — 39%–50% of every card's height) has 100% `y`-invariant left/right edge pixels and a constant solid interior, yet the renderer recomputed SDFs, `fabsf`, alpha scaling, and 1D SIMD calls on every single row.
  2. Inlining the entire rounded-quad SDF body + 256-byte edge cache inside `rasterize_quad_tile` bloated the hot sharp-quad path used by `1K/4K DIRTY` and `10K FULL`.
- **Proposed Solution**:
  - Add ABI-preserving 2D hoisted row-repeat premultiplied blend kernels (`gpui_avx512_blend_row_repeat_rgba8`, `gpui_avx2_blend_row_repeat_rgba8`, `gpui_wasm128_blend_row_repeat_rgba8` in `src/simd/simd_{avx512,avx2,wasm}.c`) that unpack source pixels and `255 - sa` inverse-alpha vectors **once** outside the vertical `rows` loop (processing 16/8/4-pixel vertical strips with strict ISO C23 §6.5.6p9 final-row pointer-advance guards), plus a zero-call inline scalar fast path for 1–2 px edges and transparent edge trimming in `blend_row_repeat_fast`.
  - Compute the middle-band 1D scanline **once** for both rounded quads (`rasterize_rounded_quad_tile`) and shadows (`rasterize_shadow_tile`, with exact covered/uncovered sub-band splitting against opaque `cover` quads), stamping left/right edges via `blend_row_repeat_fast` and solid interiors via OPT-14's 2D `blend_solid_rect_fast`.
  - Split `rasterize_rounded_quad_tile` into `static GPUI_NOINLINE` so `rasterize_quad_tile`'s sharp-quad fast path remains minimal and I-cache hot.
  - Evaluated 400-line 2D AVX-512 top/bottom corner-band kernels (`OPT-15B`) and **reverted them** after interleaved A/B showed `+4.5 µs` I-cache regression on `1K/4K DIRTY 128×128` with negligible net gain over OPT-15A.
- **Before / After Measurements (3-Round Interleaved A/B, GCC 13.3.0 `-O3 -DNDEBUG`, 4-vCPU Xeon AVX-512, 3×60 runs each)**:
  - `Render 1080p 1.5K rounded+shadow (FULL)`: **min `27,147.97–27,542.95 µs → 24,801.36–25,407.97 µs` (`1.09×–1.11×` faster; med `30,897.15–37,508.59 µs → 27,786.82–28,798.78 µs`, `-2.10` to `-9.72 ms` across all 3 rounds; mean `31,200.51–38,634.57 µs → 28,883.84–29,912.10 µs`)**
  - `Render 1080p 10K quads (FULL)`: **mean `10,957.29–11,337.71 µs → 10,712.30–10,804.92 µs`** (all 3 rounds faster)
  - Zero steady-state heap allocations (`frame_allocs = 0`) and zero public ABI changes.
- **Correctness Verification**:
  - Added `test_opt15_row_repeat_and_middle_band_bit_exact` in `tests/test_scene_renderer.c` covering AVX-512 & AVX2 `blend_row_repeat_rgba8` sweeps across `w ∈ {0, 1..33, 64, 67}`, `rows ∈ {0, 1, 5}`, alphas `{0, 1, 128, 183, 254, 255}`, plus end-to-end scalar reference comparisons for tall rounded quads (`bw ∈ {0, 1.5, 4.0}`) and black/colored shadows with partial and full opaque covers splitting the middle band: **0 mismatches**.
  - Independently audited (clean-context subagent) and verified across all 7 presets (`release`, `asan-ubsan`, `tsan`, `release-hardened`, `clang-release`, `web-scalar`, `web-simd128`).
- **Final Decision**: **KEPT**.

---

## OPT-16: Per-Worker Zero-Alloc Quarter-Corner LUT Cache, Fast Black-Alpha Span Blitters & Leaf 2D AVX-512 LUT Band Blitters

- **Problem**:
  1. Phase profiling of `Render 1080p 1.5K rounded+shadow (FULL)` (`~40.0 ms` total CPU, `27.99–29.16 ms` median wall time) showed that ~90% of the runtime beyond sharp-quad blending (`~7.7 ms` CPU) was spent recomputing `sqrtf(qx² + qy²)` and per-pixel AA/blur falloff across every rounded corner row (~30 corner rows per rounded quad and ~56 corner rows per shadow across 1,500 cards).
  2. Furthermore, `avx512_blend_span_rgba8` fell back to scalar for any `< 16`-pixel span tail (and its 16-wide main loop lacked `k_nz` zero-alpha masking for non-canonical `alpha == 0` inputs), while per-row LUT blending still incurred ~350,000 cross-TU calls/frame.
- **Root Cause**: The 4 corners of any integer-aligned rounded rectangle or drop shadow are exact reflections of a single `E × E` (`E ≤ 48`) quarter-corner kernel that depends only on style `(bg_rgba, border_rgba, rad, bw)` or `(color_rgba, rad, blur)` — independent of box `(x, y, w, h)`. Re-evaluating `sqrtf` on every corner pixel of every card repeated identical math thousands of times per frame.
- **Proposed Solution**:
  - **Per-worker Quarter-Corner LUT Cache (`src/renderer/sw_renderer.c`)**: Pre-allocate `MAX_SW_WORKERS + 1` cache-line-aligned (`alignas(64)`) per-worker `sw_corner_cache_t` slots (4 rounded-quad + 4 shadow FIFO entries, `CORNER_LUT_MAX_E = 48`, flat 1D `[48*48]` arrays for strict ISO C23 §6.5.6p9 provenance, graceful `nullptr` fallback on OOM, deterministic free in `gpui_renderer_destroy`, zero steady-state heap allocations, zero locks/contention). For exact integer-corner boxes (`|cx|, |cy| < 1e6f`, `0 ≤ hx_r, hy_r < 1e6f`, half-integer `cx/cy/hx_r/hy_r`, integer `L/R/T/B`), precompute each quarter-corner once along with tight `solid_end`/`arc_end` (quad) and `full_end`/`nz_end` (shadow) row bounds and widen the y-invariant middle band to `[T, B)` when `rad ≥ max(bw, 0.5f)`.
  - **Cross-architecture fast `uint8_t` black-shadow alpha blitters (`src/simd/simd_{avx512,avx2,wasm}.c`)**: Store 1-byte/px alpha tables (`4.6 KB` L1-hot) for black shadows (`(color & 0x00FFFFFF) == 0`) and add `gpui_{avx512,avx2,wasm128}_blend_black_alpha_u8_rgba8` with direct `255 - sa` shuffle broadcasting (`shuf_inv_lo`/`shuf_inv_hi`), skipping `vsrc` unpacking and zero chunks.
  - **Vectorized `avx512_blend_span_rgba8` & leaf 2D AVX-512 LUT band blitters (`src/simd/simd_avx512.c`)**: Vectorize the `1..15`-pixel tail and unify `k_nz` zero-alpha masking in `avx512_blend_span_rgba8`, and add zero-call leaf 2D band blitters (`gpui_avx512_blend_quad_lut_band_rgba8`, `gpui_avx512_blend_shadow_black_lut_band_rgba8`) with `int64_t` coordinate arithmetic, per-row `ext` clamping, hoisted ZMM constants, and `cached_fc` solid-span caching.
  - Evaluated a pure per-row 2D AVX-512 SDF band kernel without LUT caching first and **reverted it** after CPU-time A/B showed only ~1.6% gain (`4.28s → 4.21s`).
- **Before / After Measurements (3-Round Interleaved A/B, GCC 13.3.0 `-O3 -DNDEBUG`, 4-vCPU Xeon AVX-512, 3×60 runs each)**:
  - `Render 1080p 1.5K rounded+shadow (FULL)`: **med `27,990.72–29,157.62 µs → 15,102.10–16,085.07 µs` (`1.79×–1.85×` faster; mean `28,874.02–30,265.66 µs → 16,072.58–16,745.91 µs`, `1.80×`; min `22,848.57–24,197.09 µs → 7,709.65–12,840.39 µs`, `1.78×–3.12×`, sub-60 Hz median and sub-120 Hz min!)**
  - Total process CPU across all 7 renderer benchmarks: **`4.140–4.454 s → 3.095–3.191 s` (`-1.05` to `-1.26 s` saved every round)**
  - Isolated noise-free CPU time (`CLOCK_PROCESS_CPUTIME_ID`, 30 runs): `1.5K rounded+shadow` **`39.95 ms → 17.80 ms` (`2.24×` faster)** (`rounded quads: 20.49 → 10.04 ms`, `shadows: 20.44 → 11.04 ms`).
  - Zero steady-state heap allocations (`frame_allocs = 0`) and zero public ABI changes.
- **Correctness Verification**:
  - Added `test_opt16_corner_lut_and_black_alpha_bit_exact` in `tests/test_scene_renderer.c` covering AVX-512 & AVX2 `blend_black_alpha_u8` sweeps (`w ∈ {0, 1..33, 64, 67}`), vectorized `avx512_blend_span_rgba8` tail sweeps (`w ∈ [0..35]` incl. non-canonical `alpha == 0`), adversarial 2D LUT band bounds/overflow guards (`a_end > ext`, `lut_stride < ext`, `INT32_MIN`/`INT32_MAX`), giant scrolled boxes (`-1e10..1e10`), circles, odd dimensions, fractional corners, transparent bg/border combinations, FIFO cache eviction (>4 styles), and black/colored shadows with opaque corner covers against `ref_sdf`: **0 pixel mismatches**.
  - Independently audited by clean-context subagent (`Independent OPT-16 Safety Auditor`); all 5 findings (1 CRITICAL, 2 HIGH, 1 MEDIUM, 1 LOW) fixed and covered by permanent regression tests.
  - Verified across `release` (28/28), `asan-ubsan` (28/28), `tsan` (28/28), `release-hardened` LTO (28/28), `clang-release` (0 warnings on all OPT-16 units, all renderer/SIMD/widget/property tests pass), `web-scalar` (`242,839 B`), and `web-simd128` (`255,995 B`).
- **Final Decision**: **KEPT**.




---

## OPT-17: Bit-Exact 1-Instruction `PMULHRSW` / `VPMULHUW` SIMD Blending, Zero-PLT Inline Math & Scene-Level Tile Occlusion Fast-Skip

- **Problem**:
  1. `objdump -dr` on portable x86-64 `-O3` `sw_renderer.c.o` revealed **69 `libm` PLT call sites** (`40× floorf`, `25× ceilf`, `2× lroundf`, `2× fminf/fmaxf`) inside `clamp_f_to_i32`, `rasterize_rounded_quad_tile`, `rasterize_shadow_tile`, and `rasterize_sprite_tile` — forcing caller-saved XMM/GPR register spills and ~100K+ PLT calls per frame on dense quad/glyph workloads.
  2. Every AVX-512 and AVX2 blitter evaluated `div255_exact(x * inv)` using a 5-instruction dependent chain (`vpmullw` + `vpaddw 128` + `vpsrlw 8` + `vpaddw` + `vpsrlw 8`) on every 16-pixel / 8-pixel chunk.
  3. `rasterize_tile_row` scanned backwards through every binned command in all 510 tiles searching for a full-tile opaque cover even on scenes containing zero opaque tile-covering quads (e.g. `10K quads`, `12K glyphs`, `1.5K rounded+shadow`).
  4. `avx2_blend_span_rgba8` did not mask out non-canonical `alpha == 0` source pixels with non-zero RGB payload (`0x00123456`).
- **Proposed Solution**:
  - **Bit-exact 256-entry `PMULHRSW` scale table (`src/simd/simd_{avx512,avx2}.c`)**: A 512-byte L1-hot `int16_t[256]` lookup table (`0/65,536` mismatches vs `div255_exact(x * inv)` across every `(x, inv) ∈ [0..255]²`) replaces the entire 5-instruction scaling chain with **1 single `vpmulhrsw` instruction** (`_mm512_mulhrs_epi16` / `_mm256_mulhrs_epi16` / `_mm_mulhrs_epi16`) in solid-rect, solid-span, hoisted 2D LUT solid bands, hoisted `blend_row_repeat_rgba8` vertical strips, mono-sprite constant-color source premultiplication, and translucent glyph alpha scaling.
  - **1-instruction `VPMULHUW` `div255` (`src/simd/simd_{avx512,avx2}.c`)**: Replaces the 3-instruction `(t + (t >> 8)) >> 8` tail with `_mm512_mulhi_epu16(t, v257)` / `_mm256_mulhi_epu16(t, v257)` (`0/65,536` mismatches) across variable-alpha span, black-alpha, 2D LUT band, and mono-sprite destination scaling kernels, and adds zero-alpha lane masking to `avx2_blend_span_rgba8`.
  - **Zero-PLT inline math & Pass 1 scene occlusion flags (`src/renderer/sw_renderer.c`)**: Replaces hot `floorf`/`ceilf`/`lroundf`/`fmaxf`/`fminf` with bit-exact bounded inline helpers (`clamp_f_to_i32`, `is_exact_int_f32`, `fast_ceil_pos_i32`, Sterbenz-exact `fast_lround_f32`, `fast_fmaxf`, `fast_fminf`) with `GPUI_NOINLINE` cold fallbacks (reducing hot-path libm PLT calls from 69 to 0); hoists `total_refs` outside Pass 1's inner tile loop and tracks `has_opaque_cover` / `has_large_quad` against `min_tile_w`/`min_tile_h` (preserving partial edge-tile occlusion).
- **Before / After Measurements (3-Round Interleaved A/B + Isolated `CLOCK_PROCESS_CPUTIME_ID`, GCC 13.3.0 `-O3 -DNDEBUG`, 4-vCPU Xeon AVX-512)**:
  - **Total suite CPU across all 7 renderer benchmarks (3 rounds)**:
    - Round 1: `3.140 s → 2.760 s` (**`-12.1%`**)
    - Round 2: `3.170 s → 2.800 s` (**`-11.7%`**)
    - Round 3: `3.060 s → 2.780 s` (**`-9.2%`**)
  - **Isolated per-frame CPU time (`CLOCK_PROCESS_CPUTIME_ID`, 6/6 bit-exact framebuffer hashes)**:
    - `1080p 10K quads (FULL)`: **`10.453 ms → 8.002 ms` (`-23.4%` CPU, `1.31×` faster; min wall `3,852 → 3,118 µs`)**
    - `1080p 12K glyphs opaque (FULL)`: **`5.818 ms → 4.973 ms` (`-14.5%` CPU, `1.17×` faster; min wall `2,328 → 2,088 µs`)**
    - `1080p 12K glyphs alpha (FULL)`: **`6.661 ms → 5.803 ms` (`-12.9%` CPU, `1.15×` faster; min wall `2,670 → 2,198 µs`)**
    - `1080p 1.5K rounded+shadow (FULL)`: **`19.570 ms → 18.459 ms` (`-5.7%` CPU; min wall `13,094 → 12,148 µs`)**
    - `1080p 1K quads (FULL)`: **`3.066 ms → 2.937 ms` (`-4.2%` CPU; min wall `701 → 643 µs`)**
  - Zero steady-state heap allocations (`frame_allocs = 0`) and zero public ABI changes.
- **Correctness Verification**:
  - Added `test_opt17_pmulhrsw_and_vpmulhuw_exhaustive_bit_exact` (`tests/test_simd.c`, verifying all `256 × 256 = 65,536` alpha×channel pairs, non-canonical `0x00123456` on AVX2 & AVX-512, and all 256 glyph coverage values across opaque/translucent colors) and `test_opt17_zero_plt_rounding_and_occlusion_edge_cases` (`tests/test_scene_renderer.c`, covering `10.4999990f`/`20.5f`/`-0.5f`/`-0.49999997f` Sterbenz rounding and non-64-multiple `100×100` partial edge-tile opaque occlusion).
  - Independently audited by clean-context subagent (`Independent OPT-17 Safety Auditor`): all 65,536 SIMD pairs, 11,436 float32 boundaries, C23 provenance, and TSan visibility verified **PASS**; both audit findings (`uint64_t total_refs` overflow guard for 32-bit `wasm32`, `-0.01f` ULP margin on `min_tile_w/h` + regression test, plus slow-path `int32_t` bounds clamps) fixed and verified across all 7 presets (`release`, `asan-ubsan`, `tsan`, `release-hardened`, `clang-release`, `web-scalar`, `web-simd128`).
- **Final Decision**: **KEPT**.

---

## OPT-18: Precomputed 1D Middle-Band Corner LUT Strips, 2D Hoisted Black-Shadow Row-Repeat SIMD & Covered Black-Shadow Corner-Band Splitting

- **Problem**:
  1. Isolated `CLOCK_PROCESS_CPUTIME_ID` profiling of `Render 1080p 1.5K rounded+shadow (FULL)` after OPT-17 (`18.10 ms` CPU total: `11.47 ms` shadows + `9.39 ms` rounded quads) showed that even on LUT-cached integer cards, the middle vertical band `[T, B)` still recomputed `quad_sdf_color_fast` / `shadow_color` scalar per tile, wrote a stack `edge_buf`/`mid_src` buffer, and blended black shadow edges as full 4-byte RGBA spans instead of 1-byte alpha strips.
  2. When an opaque card covered part of a black drop shadow's top or bottom corner band (`offset_y != 0`), `band_covered` ejected the entire corner band out of the leaf hoisted AVX-512 band kernel (`gpui_avx512_blend_shadow_black_lut_band_rgba8`) back into per-row `render_shadow_lut_row_clipped` dispatch.
  3. Non-LUT setup clamping (`inner_x/y`, `left/right`, `gpui_nextup_f32`) ran unconditionally before the LUT fast-path check.
- **Proposed Solution**:
  - **Precomputed 1D middle-band LUT strips (`src/renderer/sw_renderer.c`)**: Reuse `lut->flat_col[]` computed once in `get_quad_corner_lut` / `get_shadow_corner_lut` to store reversed `mid_left[]` (`mid_solid_end`, `mid_arc_end`) and `mid_black_left[]` / `mid_black_right[]` (`mid_full_end`, `mid_nz_end`), eliminating all per-tile scalar SDF loops and stack buffers in both rounded-quad and shadow LUT middle bands while deferring non-LUT clamp setup past the LUT return.
  - **2D hoisted `uint8_t` black-shadow row-repeat SIMD (`src/simd/simd_{avx512,avx2}.c`, `src/simd/simd_internal.h`)**: Add `gpui_avx512_blend_black_row_repeat_u8_rgba8` (16-wide hoisted `PMULHRSW` vertical strips) and `gpui_avx2_blend_black_row_repeat_u8_rgba8` (8-wide hoisted `PMULHRSW` vertical strips) with `blend_black_row_repeat_u8_fast` zero-trimming and 1–2 px scalar fast paths.
  - **Covered black-shadow corner-band vertical splitting (`src/renderer/sw_renderer.c`)**: Partition covered top/bottom black-shadow corner bands into `[band_y0, cov_y0)`, `[cov_y0, cov_y1)` (clipped to `[rx0, skip_left)` and `[skip_right, rx1)`), and `[cov_y1, band_y1)` so 100% of black-shadow corner rows remain inside the hoisted AVX-512 leaf kernel, with `has_cov = (skip_right > skip_left) && (skip_bottom > skip_top)`.
  - **Reverted sub-experiment**: Evaluated single-ZMM `<=8 px` `_mm512_cvtusepi16_epi8` (`vpmovuswb`) narrow-width branches inside `simd_avx512.c` and **reverted them** after interleaved A/B showed `1K quads (FULL)` min regressed (`674 → 886 µs`) and `1.5K rounded quads ONLY` regressed (`9.45 → 9.70 ms`) due to port-5 narrow/permute overhead and extra per-row branch pressure.
- **Before / After Measurements (3-Round Interleaved A/B + Isolated `CLOCK_PROCESS_CPUTIME_ID`, GCC 13.3.0 `-O3 -DNDEBUG`, 4-vCPU Xeon AVX-512)**:
  - **Isolated per-frame CPU time (`CLOCK_PROCESS_CPUTIME_ID`, 3 rounds × 40 frames)**:
    - `1.5K shadows ONLY`: **`11.468 ms` (`10.82–11.70 ms`) → `10.450 ms` (`10.36–11.46 ms`) median (`-8.9%` CPU, 3/3 rounds win)**
    - `1.5K rounded+shadow BOTH`: **`18.102 ms` (`17.82–18.22 ms`) → `16.508 ms` (`15.59–17.57 ms`) median (`-8.8%` CPU, 3/3 rounds win)**
  - **Wall-clock `bench_renderer` (3 rounds × 60 frames)**:
    - `Render 1080p 1.5K rounded+shadow (FULL)`: **med `15.28 ms` (`15.12–15.35 ms`) → `12.65 ms` (`12.45–14.89 ms`, `-17.2%` faster, 3/3 rounds win; P95 `19.40–23.37 ms → 16.58–19.91 ms`)**
    - `Render 1080p 1K quads (FULL)`: **`681–768 µs → 680–768 µs` min** (`0%` regression)
    - `Render 1080p 1K quads (DIRTY 128x128)`: **`31.83 → 31.34 µs` median** (`0%` regression)
  - Zero steady-state heap allocations (`frame_allocs = 0`) and zero public ABI changes.
- **Correctness & Independent Safety Audit**:
  - Added `test_opt18_midband_lut_and_black_row_repeat` in `tests/test_scene_renderer.c` (width sweep `{0, 1..33, 48}` × rows `{0, 1, 5}` incl. non-canonical dst pixels on AVX2 & AVX-512, plus 65,536-pixel mathematical SDF reference check across opaque positive/negative-offset covered cards, clipped colored shadows, `rad == bw`, `bg alpha == 0`, `border alpha == 0`, `L == R` vertical pill, and opaque pill button covers): **0 pixel mismatches**.
  - Independently audited by clean-context subagent (`Independent OPT-18 Safety Auditor`): caught **1 CRITICAL** bug (`has_cov` missing `skip_bottom > skip_top`, which double-blended AVX-512 corner rows on short opaque pill-button covers) and **1 LOW** test-coverage gap — both fixed immediately with permanent regression tests.
  - Verified across all 7 presets: `release` (`28/28`), `asan-ubsan` (`28/28`, `0` leaks/UB), `tsan` (`28/28`, `0` races), `release-hardened` LTO (`28/28`), `clang-release` (`28/28`, `0` warnings), `web-scalar` (`0` warnings), and `web-simd128` (`0` warnings).
- **Final Decision**: **KEPT**.

---

## OPT-19: 16-Wide AVX-512 Glyph Blitter + Worker-Local L1D/dTLB-Hot 16 KB Tile Scratchpad (`src/simd/simd_avx512.c`, `src/simd/simd_{avx2,wasm}.c`, `src/renderer/sw_renderer.c`)

- **Problem**:
  1. `gpui_avx512_blit_mono_sprite_rgba8` processed monochrome glyphs in 8-pixel halves using port-5-heavy `vpermw` + `vpmovuswb` narrowing, leaving half of the 512-bit AVX-512 throughput unused on text-heavy frames and executing full read-modify-write blending even on solid opaque glyph stems (`cov == 255 && alpha == 255`).
  2. On a 1920-wide framebuffer (`7,680 B/row`), every `64×64` tile spanned **120 separate 4 KB virtual pages** (thrashing the 64-entry L1 dTLB on every primitive) and aliased L1D cache sets every 8th scanline (`gcd(7680, 4096) = 512`), stalling all dense full-frame workloads (`10K quads`, `12K glyphs`, `1.5K rounded+shadow`).
- **Proposed Solution**:
  - **OPT-19A — True 16-wide AVX-512 glyph blitter (`src/simd/simd_avx512.c`)**: Vectorize `gpui_avx512_blit_mono_sprite_rgba8` across 16 pixels per iteration using in-lane `unpacklo_epi8`/`unpackhi_epi8` + `vpshufb` + `packus_epi16` + `PMULHRSW`/`VPMULHUW` bit-exact math, with zero-row skip (`k_nz16 == 0`) and solid-stem opaque direct-store fast path (`k_nz16 == k_full16`).
  - **OPT-19B — Worker-local 16 KB L1D/dTLB-hot tile scratchpad (`src/renderer/sw_renderer.c`, `src/simd/simd_{avx512,avx2,wasm}.c`)**: Embed `alignas(64) uint32_t tile_buf[TILE_SIZE * TILE_SIZE]` (`16 KB` = only **4** contiguous 4 KB pages, stride 64, zero L1D set aliasing, zero cross-worker false sharing) inside each worker's `sw_corner_cache_t`. Route all rasterizers through `sw_target_t { fb, stride, off_x, off_y }` with `dst`-at-`x0` SIMD span indexing (`dst + (x - x0)`). Activate `tile_buf` adaptively when `r->width >= 1024` and tile command count meets `scratch_min` (`>= 3` on full-frame redraws; `>= 16` on partial dirty-rect redraws so sparse incremental updates incur zero flush overhead), then flush linearly once to `r->framebuffer`.
- **Before / After Measurements (3-Round Interleaved A/B + Isolated `CLOCK_PROCESS_CPUTIME_ID`, GCC 13.3.0 `-O3 -DNDEBUG`, 4-vCPU Xeon AVX-512)**:
  - **Isolated per-frame CPU time (`CLOCK_PROCESS_CPUTIME_ID`, 3 rounds × 40 frames)**:
    - `10K quads (a=210)`: **`8.509 ms` (`8.309–8.652 ms`) → `7.283 ms` (`7.244–7.656 ms`, `-14.4%` CPU, `1.17×` faster, 3/3 wins)**
    - `12K glyphs opaque (a=255)`: **`5.375 ms` (`4.806–5.418 ms`) → `4.551 ms` (`4.489–4.864 ms`, `-15.3%` CPU, `1.18×` faster, 3/3 wins)**
    - `12K glyphs alpha (a=192)`: **`5.670 ms` (`4.652–5.718 ms`) → `4.988 ms` (`4.920–5.072 ms`, `-12.0%` CPU)**
    - `1.5K rounded+border ONLY`: **`9.320 ms` (`9.191–9.588 ms`) → `8.334 ms` (`8.262–8.632 ms`, `-10.6%` CPU, 3/3 wins)**
    - `1.5K shadows ONLY`: **`9.398 ms` (`9.234–9.470 ms`) → `8.212 ms` (`8.190–8.212 ms` clean rounds; `cpu_min 8.790 → 8.009 ms`, 3/3 wins)**
    - `1.5K rounded+shadow BOTH`: **`16.126 ms` (`15.967–16.165 ms`) → `15.162 ms` (`15.037–15.185 ms`, `-6.0%` CPU, 3/3 wins)**
  - **Wall-clock `bench_renderer` (3 rounds × 60 frames)**:
    - `Render 1080p 12K glyphs opaque (FULL)`: **med `7,112 µs` (`5,201–7,174 µs`) → `4,095 µs` (`3,659–4,255 µs`, `-42.4%` wall-clock, 3/3 wins)**
    - `Render 1080p 1.5K rounded+shadow (FULL)`: **med `12,450 µs` (`12,428–12,572 µs`) → `11,954 µs` (`11,949–11,979 µs`, sub-12 ms, 3/3 wins)**
    - `Render 1080p 1K quads (FULL)`: **med `1,908 µs` → `1,465 µs` (3/3 wins)**
    - `Render 1080p 1K quads (DIRTY 128x128)`: **`31.34 µs → 31.41 µs` (`0.0%` regression)**
    - `Render 4K 1K quads (DIRTY 128x128)`: **`24.13 µs → 24.15 µs` (`0.0%` regression)**
  - Zero steady-state heap allocations (`frame_allocs = 0`) and zero public ABI changes.
- **Correctness & Independent Safety Audit**:
  - Added `test_opt19_avx512_glyph16_and_tile_scratchpad_bit_exact` in `tests/test_scene_renderer.c`: exact-size heap ASan verification across widths `0..35` × 5 color/alpha modes (incl. sparse `0/255` solid-stem, `sa=0`, `rows=0`, `sa=1` all-zero `veff16`, `dst=0/0xFFFFFFFF`), direct `x0=13..50` AVX2/AVX-512 span verification, and `1050×270` (`tiles_y=5`, exercising parallel worker `tile_buf` slots under TSan + partial edge tiles `tw=26, th=14`) mixed dense scene with opaque covered black-shadow LUT, fractional covered shadow, negative/clipped bounds, and `>=16`-cmd dirty-rect scratchpad verified **100% bit-exact** against independent scalar math.
  - Independently audited by clean-context subagent (`Independent OPT-19 Safety Auditor`): **ZERO CRITICAL / ZERO HIGH** issues; all MEDIUM/LOW test-coverage & `dst`-parameter documentation recommendations implemented immediately.
  - Verified across all 7 presets: `release` (`28/28`), `asan-ubsan` (`28/28`, `0` leaks/UB), `tsan` (`28/28`, `0` races), `release-hardened` LTO (`28/28`), `clang-release` (`28/28`, `0` warnings), `web-scalar` (`0` warnings, `[web_verify] PASS`), and `web-simd128` (`0` warnings, `[web_verify] PASS`).
- **Final Decision**: **KEPT**.

---

## OPT-20: Precomputed PMULHRSW LUT Scale Corner Bands, Pass-1 Clipped Pixel-Box Caching & Zero-Wakeup Small-Scene Path (`src/simd/simd_avx512.c`, `src/simd/simd_internal.h`, `src/renderer/sw_renderer.c`)

- **Problem**:
  1. In `gpui_avx512_blend_shadow_black_lut_band_rgba8` and `gpui_avx512_blend_quad_lut_band_rgba8`, every corner-arc pixel still ran a 15–18 instruction `mullo + add(128) + mulhi(257)` blend (plus XMM→ZMM conversion and alpha subtraction) inside a generic multi-chunk loop with 17 stack-spilled parameters, even though LUT entries are precomputed once per style and >95% of corner arcs are `<= 16 px`.
  2. Pass 1 (`cmd_tile_range`) already computed clipped integer pixel bounds `[ix0, iy0, ix1, iy1)`, discarded them after converting to tile indices, and forced Pass 3 (`rasterize_quad_tile`, `rasterize_shadow_tile`, `rasterize_sprite_tile`) to recompute 4 float min/max + 4 `clamp_f_to_i32` conversions (plus sprite rounding and atlas-bounds clamping) for every tile a command touched.
  3. Empty/minimal full frames (`total_refs < 64`) woke 3 worker threads via `pthread_cond_broadcast`, costing `2.08 ms` CPU / `2.79 ms` wall vs `0.59 ms` CPU / `0.63 ms` wall inline.
- **Proposed Solution**:
  - **Precomputed PMULHRSW scale LUTs & compact band-arg structs (`src/simd/simd_internal.h`, `src/simd/simd_avx512.c`, `src/renderer/sw_renderer.c`)**:
    - Expose a single authoritative `gpui_pmulhrsw_scale[256]` table (`0/65,536` mismatches).
    - Pack black shadow corners into a zero-extra-byte union member `data.black_packed` (`0U` iff `sa == 0`, else `(sa << 24) | (uint16_t)gpui_pmulhrsw_scale[255 - sa]`, keyed on `is_packed`), cutting `avx512_blend_black_packed_hoisted` from 18 vector ops (with 6 multiply/add ops + XMM→ZMM conversions) down to 11 pure-ZMM ops with `2× vpmulhrsw`.
    - Precompute `int16_t scale_left/right` in `sw_quad_corner_lut_t`, use unaligned `_mm256_loadu_epi16` + `2× vpmulhrsw` in `avx512_blend_span_scaled_hoisted`, add unrolled `<= 16 px` single-chunk arc fast paths and 32-px unrolling in `avx512_blend_solid_hoisted`, and pass band parameters via compact structs (`gpui_quad_lut_band_args_t`, `gpui_shadow_lut_band_args_t`).
  - **Pass-1 clipped pixel-box caching (`src/renderer/sw_renderer.c`)**:
    - Repurpose `r->cmd_ranges` (`4 × uint16_t`, zero extra memory; `static_assert(MAX_RENDERER_DIM < UINT16_MAX)`) to cache `{ix0, iy0, ix1, iy1}` via `cmd_pixel_box`, culling `alpha == 0` shadows/sprites in Pass 1 while preserving `alpha == 0` quad `last_pixels_shaded` semantics (`wasm_tile_rows` contract).
    - Derive tile indices via shift in Pass 1/Pass 2 (hoisting `has_dirty` outside Pass 2 and writing `cmd_ranges[0..3]` only for non-culled commands so dirty-rect frames incur zero extra memory stores), and replace all per-tile float clamping in Pass 3 with 4 integer `cmov`s.
  - **Zero-wakeup small-scene threshold**: Gate `use_parallel` on `total_refs >= 64U` so empty/minimal frames run inline without futex wakeups.
  - **Reverted sub-experiment**: Evaluated a standalone 512-bit AVX-512 `copy_rect` tile flush + specialized `fill_rect`/`blend_solid_rect` branch dispatch (OPT-20A) and **reverted it** after 3-round interleaved A/B showed `±1%` noise with no statistically significant speedup.
- **Before / After Measurements (3-Round Interleaved A/B + Isolated `CLOCK_PROCESS_CPUTIME_ID`, GCC 13.3.0 `-O3 -DNDEBUG`, 4-vCPU Xeon AVX-512)**:
  - **Isolated per-frame CPU time (`CLOCK_PROCESS_CPUTIME_ID`, 3 rounds × 25 frames)**:
    - `1.5K rounded+shadow BOTH`: **`cpu_med 15.720 / 15.198 / 14.662 → 14.127 / 14.723 / 14.509 ms` (3/3 wins, best `-10.1%`); `cpu_min 14.784 / 14.845 / 14.381 → 13.737 / 14.016 / 13.934 ms` (3/3 wins, `-5.3%` avg)**
    - `1.5K rounded+border ONLY`: **`cpu_min 8.521 / 7.975 / 8.370 → 7.670 / 7.794 / 7.525 ms` (3/3 wins, `-7.5%` avg; clean-round `cpu_med 8.741 → 7.901 ms` / `8.572 → 7.760 ms`, `-9.5%`)**
    - `1.5K shadows ONLY`: **`cpu_min 8.231 / 7.886 / 8.018 → 7.342 / 7.607 / 7.403 ms` (3/3 wins, `-7.4%` avg)**
    - `12K glyphs opaque (a=255)`: **`cpu_med 4.612 / 4.449 / 4.927 → 4.485 / 4.243 / 3.605 ms` (3/3 wins)**
    - `12K glyphs alpha (a=192)`: **`cpu_med 7.596 / 4.914 / 5.185 → 4.735 / 4.842 / 4.205 ms` (3/3 wins)**
    - `10K quads (a=210)`: **clean rounds `7.225 → 6.719 ms` (`-7.0%`), `7.168 → 6.544 ms` (`-8.7%`); `cpu_min 6.906 → 6.217 ms` (`-10.0%`)**
  - **Wall-clock `bench_renderer` (3 rounds × 60 frames)**:
    - `Render 1080p 1.5K rounded+shadow (FULL)`: **med `12,385 / 11,958 / 12,064 µs → 10,823 / 11,648 / 11,727 µs` (3/3 wins, mean `12,289 → 11,362 µs`, `-7.5%`)**
    - `Render 1080p 1K quads (DIRTY 128x128)`: **`31.39–31.61 µs → 31.35–31.42 µs` (`0.0%` regression)**
    - `Render 4K 1K quads (DIRTY 128x128)`: **`24.12–24.15 µs → 24.23 µs` (`0.0%` regression)**
  - Zero steady-state heap allocations (`frame_allocs = 0`) and zero public ABI changes.
- **Correctness & Independent Safety Audit**:
  - Added `test_opt20_pmulhrsw_lut_and_pixel_box_bit_exact` in `tests/test_scene_renderer.c` covering `<16px`, exact `16px`, and `>16px` (`34px`) quad & packed black-shadow LUT arcs against scalar reference, empty scene (`< 64` refs), `alpha == 0` quad `last_pixels_shaded` preservation (`200`), `alpha == 0` shadow/sprite & `NaN`/`Inf`/`nullptr`-atlas safety, tile-boundary sprite rounding (`63.6f`), negative sprite offset (`-5.4f`), oversized atlas clamping, parallel `>= 64` tile-ref rendering, and straddling dirty rects `[64, 64, 128, 128)` verified bit-exact against an independent pixel-level scalar oracle.
  - Independently audited by clean-context subagent (`Independent OPT-20 Safety Auditor`): **ZERO CRITICAL / ZERO HIGH** issues; all 2 MEDIUM (test-only) and 5 LOW recommendations resolved immediately (shared `gpui_pmulhrsw_scale`, `_mm256_loadu_epi16`, non-x86_64 `pack` guard, documented `black_packed` encoding invariant, independent scalar oracle in OPT-20 test).
  - Verified across all 7 presets: `release` (`28/28`), `asan-ubsan` (`28/28`, `0` leaks/UB), `tsan` (`28/28`, `0` races), `release-hardened` LTO (`28/28`), `clang-release` (`28/28`, `0` warnings), `web-scalar` (`0` warnings, `[web_verify] PASS`), and `web-simd128` (`0` warnings, `[web_verify] PASS`).
- **Final Decision**: **KEPT**.


