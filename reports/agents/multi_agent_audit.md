# Independent Multi-Agent Validation Audit Synthesis

Five independent read-only validation agents were invoked concurrently with clean, isolated contexts (zero shared findings prior to completion) against `/home/antigravity/gpui-c` on 2026-12-28:

| Agent | Role | Conversation ID | Scope |
|---|---|---|---|
| Agent 1 | Architecture & Correctness | `d6fb069d004b54486675c473361cb5a1` | Architecture, C23 API/ABI, parity, portability, ownership |
| Agent 2 | Performance Engineering | `e0c0ca0872eb6cc06f0df18841ef7a1b` | Complexity, cache locality, SIMD, allocations, benchmarks |
| Agent 3 | Memory Safety & Reliability | `0d2730994c332f9fc2e224fabbafcbc7` | Checked math, bounds, OOM unwind, UAF/alignment, NaN/Inf UB |
| Agent 4 | Formal Verification & Concurrency | `1f14367f7c3047b1e28c7e91ccf6168c` | TLA+/TLC, CBMC, atomics, lock-free queues, scheduler |
| Agent 5 | Independent QA & Compatibility | `849fc359e7bf7024770dd10602c0946d` | Test rigor, edge cases, Clang ASan, A11y, licensing/truthfulness |

## Cross-Validated Findings & Remediation Plan

### 1. Memory Safety, Checked Math & NaN/Inf Sanitization (Agents 1, 3, 4, 5)
- `config.h`: Fix `GPUI_RESTRICT` for C++ (`__restrict__` / empty), add `GPUI_STATIC` guard, add `gpui_isfinite_f32`/`gpui_isfinite_f64` helpers; fix `gpui_status_t : int32_t` in `error.h`.
- `memory.c`: Fix `gpui_arena_alloc` absolute address alignment (`(uintptr_t)arena->base + offset`), fix `dbg_should_fail` `memory_order_acquire` pairing, eliminate 64-bit `divq` in `gpui_slab_free` via `stride_shift`, use `realloc` in `sys_realloc` when `align <= alignof(max_align_t)`.
- `collections.c`: Fix OOM unwind `s->capacity` assignment order in `gpui_sparse_set_init`, fix `gpui_spsc_approx_len` unsigned underflow (load `head` before `tail`) + add shadow `cached_head`/`cached_tail`, cache-line pad `mpsc_cell_t` + `_mm_pause()`, guard `gpui_fenwick_init`/`set` against `NaN`/`Inf`, replace byte-at-a-time FNV-1a with fast 8-byte word hash.
- `entity_store.c`: Fix OOM unwind `s->live_cap` order and re-entrant destructor teardown loop.
- `reactive_graph.c`: Add `in_flush` re-entrancy protection + monotonic `epoch` counter for multi-window dirty tracking + `gpui_ckd_mul_size`.
- `intern.c`, `table.c`, `piece_table.c`, `a11y.c`, `layout_engine.c`, `scene.c`, `spatial_index.c`, `platform_x11.c`: Add `gpui_ckd_mul_size`/`gpui_ckd_add_size`, enforce `row_count <= UINT32_MAX`, NUL-terminate `columns[c].title`, validate `isfinite()` on geometry/scroll/ratios/font sizes, prevent float-to-`int32_t` UB.
- `text_engine.c`: Enforce `atlas_w/h <= 65535`, `len <= INT_MAX` for HarfBuzz, check FreeType `FT_PIXEL_MODE_GRAY` and negative `pitch`, clear glyph/shape caches on `gpui_text_load_font()`, verify exact UTF-8 bytes on shape cache hit, skip FriBidi on pure ASCII.
- `app.c`: Copy `allocator` into `gpui_window_t`, track registered windows in `gpui_app_t` to eliminate `win->app` teardown UAF, track `last_seen_reactive_epoch` per window, adapt scene primitive capacities to `frame_arena_reserve_bytes`.

### 2. Concurrency & Formal Verification (Agents 1 & 4)
- `scheduler.c`: Pack spawned worker handles at `workers[spawned++]`, store `workers_cap` for accurate `free`, fail create if `spawned == 0`, guard `shutdown` with `shutting_down`, return `GPUI_ERR_CANCELLED` in `wait_idle` if shutting down while active, use `CLOCK_MONOTONIC` condvar clock, break on any `pthread_cond_timedwait` error, use `gpui_ckd_mul_size`.
- `sw_renderer.c` / `vk_renderer.c`: Report `GPUI_BACKEND_SOFTWARE_SIMD` honestly (never falsely claim `GPUI_BACKEND_VULKAN` on CPU path), store `char backend_name[96]` inline in `gpui_render_stats_t`, enforce dimension cap (`<= 32768`), clamp coords before `int32_t` cast, enforce `DEV_HEALTHY`/`DEV_LOST` state transitions.
- `specs/tla/`: Strengthen `EventLoopScheduler.tla` and `ReactiveDependencyGraph.tla` (remove vacuous flags, add real temporal properties) and expand `tests/cbmc/verify_core.c` to verify `gpui_ckd_mul_size`, `gpui_ckd_sub_size`, and arbitrary alignments.

### 3. Performance Engineering Optimizations (Agent 2)
- **P0**: 2-pass CSR per-tile command binning in `sw_renderer.c` (eliminates `O(T * C)` 5.1M command checks at 1080p 10K quads!).
- **P1**: Fix SSE4.2 & AVX2 `hit_test_rects_soa` / `intersect_rects_soa` 40% regression (vector mask pack instead of `movemask` + scalar unpack); fix `validate_utf8` SIMD resume after non-ASCII codepoint; add AVX-512 masked tails (`_mm512_maskz_loadu_epi32`/`_mm512_mask_storeu_epi32`); cache `gpui_simd_get()` pointer.
- **P1**: Piece Table single-pass `delete_raw` (`O(P)` instead of `O(K*P)`), fast 8-byte SWAR `count_newlines` on `min(split, len - split)`.
- **P2**: Layout Engine delete redundant Flex Pass 2, hoist `inv_total_grow`, fix `GPUI_DISPLAY_NONE` visible count, cap recursion depth.
- **P2**: Slab `stride_shift` (eliminate 64-bit `divq`), 8-byte word hashing (`gpui_hash_bytes`), SPSC shadow `cached_head`/`cached_tail`.

### 4. Kit Widgets, QA, Build & Truthfulness (Agents 1 & 5)
- `widgets.c`: Fix double-active tab paint bug, emit A11y AFTER `gpui_window_set_focus`, NaN-safe clamps, modal scrim hitbox blocking, focus ring on `GPUI_BTN_DANGER`.
- `editor.c`: UTF-8 codepoint-aware backspace (never splits multi-byte codepoints), guard `bounds.h`/`line_height`.
- `virtual_list.c`: Re-clamp `scroll_offset` on `gpui_vlist_set_item_height`, NaN-safe checks.
- `CMakeLists.txt`: Remove `-fPIE` from shared `gpui_c_obj`, stop leaking `INTERFACE` link flags, add `c_std_23` PUBLIC feature, add `Libs.private` to `gpui-c.pc.in`.
- `tests/`: Fix NaN-blind `TEST_ASSERT_NEAR_F`, remove hardcoded developer paths, add regression tests for EVERY single bug found above, run `clang-asan-ubsan`, `clang-tidy`, `cppcheck -Dnullptr=NULL`, and Valgrind on all tests.
