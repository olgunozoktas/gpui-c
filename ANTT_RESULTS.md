# AnTT Polyglot formal verification

The cloud verification run used AnTT Polyglot 2.1.1 at `f7ad188`. It proved all 12 GPUI-C contracts and 28 arithmetic guards, plus 26 contracts and 50 guards in the pinned GSAP-C dependency. The two runs assumed 12 and 26 preconditions respectively. Neither reported refusals, skips or toolchain failures. The threshold in `--min-obligations` counts contracts only. Run `scripts/run_antt_if_available.sh` with `ANTT_BIN` pointing to the built CLI for the [core SARIF report](reports/antt/gpui_verified.sarif).

## Earlier verification with AnTT Polyglot 2.0.0

`olgunozoktas/antt-polyglot` (`200ff8c1838629ce06019e3c53d438ccb528b489`, Apache-2.0) was attached to project resources, built locally (`antt 0.0.0`), and executed directly against both GPUI-C's verified core kernels and the pinned GSAP-C verified kernel.

## Executed Commands & Exact Verdicts

### 1. GPUI-C Verified Core Arithmetic & Boundary Kernels (`src/core/gpui_verified.c`)
- **Command**: `antt verify --lang c --only-antt src/core/gpui_verified.c` (plus `--json` saved to `reports/antt/gpui_verified.json`)
- **Result**: **PASS — 40 proved [12 contracts, 28 guards], 0 refused, 0 skipped, 12 preconditions assumed, 0 toolchain failures, 0 error diagnostics**
- **Verified Functions**:
  1. `gpui_verified_clamp_i32` (signed `ℤ` mode: clamp range + `i32` overflow safety)
  2. `gpui_verified_ring_next` (unsigned `ℕ` mode: `< cap` + `u32` overflow safety)
  3. `gpui_verified_align_up_64` (alignment `[offset, offset + 63]`, div-by-zero, underflow, overflow safety)
  4. `gpui_verified_fb_bytes` (`width * height * 4 <= 268435456` for `1..8192`, `u32` overflow safety)
  5. `gpui_verified_tile_count` (`(dim + 63) / 64` in `[1..128]`, div-by-zero & overflow safety)
  6. `gpui_verified_binding_next_gen` (`gen + 1` non-zero monotonicity & overflow safety)
  7. `gpui_verified_binding_matches` (pure `uint32_t` binding slot/generation/active validation)
  8. `gpui_verified_span_in_bounds` (`offset + len <= total_bytes` linear-memory bounds check, subtraction underflow & overflow safety)
  9. `gpui_verified_sb_write_len` (`gpui_strbuf_t` NUL-preserving write clamp: `len + result < cap`, underflow & overflow safety)
  10. `gpui_verified_plugin_can_register` (`gpui_plugin_registry_t` ABI version & capacity gate)
  11. `gpui_verified_entity_is_inline` (SBO inline threshold verification)
  12. `gpui_verified_focus_step` (keyboard focus ring forward/reverse wraparound `< count`, underflow & overflow safety)

### 2. Pinned GSAP-C Verified Kernel (`deps/src/gsap-c/src/gsap_verified.c` @ `f234a8d2daaf`)
- **Command**: `antt verify --lang c --only-antt deps/src/gsap-c/src/gsap_verified.c`
- **Result**: **PASS — 76 proved [26 contracts, 50 guards], 0 refused, 0 skipped, 26 preconditions assumed, 0 toolchain failures, 0 error diagnostics**

## Combined Summary

| Target | Contracts | Guards | Total Proved | Refused | Skipped | Status | Artifact |
|---|---:|---:|---:|---:|---:|---|---|
| `src/core/gpui_verified.c` | 12 | 28 | **40** | 0 | 0 | **PASS** | `reports/antt/gpui_verified.{txt,json}` |
| `deps/src/gsap-c/src/gsap_verified.c` | 26 | 50 | **76** | 0 | 0 | **PASS** | `reports/antt/gsap_verified.txt` |
| **Combined** | **38** | **78** | **116** | **0** | **0** | **PASS** | `scripts/run_antt_if_available.sh` |

## Scope & Honest Boundaries
- AnTT Polyglot proofs are zero-axiom kernel-checked mathematical proofs of the annotated C functions under their stated `@antt requires:` preconditions.
- They do **not** constitute a whole-program proof of unannotated C files (`sw_renderer.c`, `layout_engine.c`, `gsap_core.c`), which are separately verified by ASan+UBSan+TSan, Valgrind, 7 TLA+/TLC specs (`GsapBridgeLifecycle.tla` + 6 core specs), CBMC (`tests/cbmc/verify_core.c`), and runtime tests.
- AnTT Polyglot is strictly an optional formal verification tool and is **not** part of the product build or runtime dependency closure.
