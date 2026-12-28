# GPUI-C Security & Memory Safety Engineering

## 1. Security-by-Design Controls Implemented
- **Checked Integer Arithmetic**: All buffer sizing, allocation multiplication, and alignment computations use `gpui_ckd_add_size`, `gpui_ckd_sub_size`, `gpui_ckd_mul_size`, and `gpui_align_up_checked` (ISO C23 `<stdckdint.h>` with portable overflow-safe fallbacks, formally verified in CBMC).
- **Generational Handles (`gpui_handle_t`)**: 24-bit generation counter with permanent slot retirement at `GPUI_HANDLE_MAX_GEN` prevents use-after-free and ABA aliasing on entity references.
- **Bounds & Input Validation**:
  - Framebuffer dimensions capped (`<= 32768 × 32768`), glyph atlas coordinates capped (`<= 65535`), layout recursion capped (`MAX_LAYOUT_DEPTH = 256`), dock recursion capped (`depth < 64`).
  - NaN/Inf sanitization on float geometry, ratios, progress/slider values, easing/spring inputs, and Fenwick weights prevents UB on float-to-integer casts.
  - Strict NUL-termination guarantees on fixed-width strings (`a11y_node_t.label`, `table_column_t.title`, `dock_node_t.title` via `memchr`).
  - Explicit UTF-8 length bounds (`<= INT_MAX` before HarfBuzz `int` APIs) and exact byte-level verification on text shape cache hits (preventing hash-collision data confusion).
  - FreeType glyph rasterizer verifies `FT_PIXEL_MODE_GRAY` and handles signed negative `pitch` safely.
- **Hard Allocation Caps**: `gpui_debug_allocator_create(max_bytes)` enforces deterministic hard memory budgets and supports OOM fault-injection testing.

## 2. Production Hardening Flags (`release-hardened` Preset)
Verified to build warning-free (`-Werror`), pass 11/11 CTest suites, and stay within 360 Hz frame budget on 1080p 1K quads (2.36 ms median):
- `-fstack-protector-strong`
- `-D_FORTIFY_SOURCE=3`
- `-fcf-protection=full` (Intel CET `endbr64` verified in `objdump` disassembly)
- `-fno-strict-overflow`
- `-fvisibility=hidden`
- `-Wl,-z,relro,-z,now,-z,noexecstack`

*Note*: Shared library object files (`gpui_c_obj`) use `-fPIC` (never `-fPIE`, which would break shared library linking).

## 3. Static & Dynamic Security Verification
| Tool | Scope | Result |
|---|---|---|
| GCC 13 `-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wformat=2 -Wstrict-prototypes -Wmissing-prototypes -Wundef -Wcast-align -Wdouble-promotion -Werror` | All 32 C sources + 17 headers + tests/benchmarks/examples | **0 warnings** |
| Clang 18 (same strict `-Werror` flags + ThinLTO) | All targets | **0 warnings** |
| GCC 13 ASan + UBSan + LSan (`asan-ubsan`) | 11/11 test suites | **0 errors, 0 leaks** |
| Clang 18 ASan + UBSan (`clang-asan-ubsan`) | 11/11 test suites | **0 errors** |
| GCC 13 ThreadSanitizer (`tsan`) | 11/11 test suites (incl. 500K SPSC & 4-producer MPSC) | **0 data races** |
| Valgrind Memcheck (`--fair-sched=yes --leak-check=full`) | 11/11 test binaries | **0 errors, 0 definitely/indirectly lost** |
| Cppcheck (`-Dnullptr=NULL --enable=warning,performance,portability`) | 32/32 sources + headers | **0 warnings/errors** |
| Clang-Tidy (`reports/sanitizers/clang_tidy.log`) | Core, reactive, layout, scene, kit, app, platform | Executed; remaining diagnostics are C11 Annex K (`memset_s`/`memcpy_s` unavailable on glibc) and minor readability suggestions |
| CBMC 5.95.1 (`--bounds-check --pointer-check --signed-overflow-check --unsigned-overflow-check --div-by-zero-check --conversion-check`) | `tests/cbmc/verify_core.c` | **63/63 properties SUCCESSFUL** |
