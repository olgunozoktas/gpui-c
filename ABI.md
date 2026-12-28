# GPUI-C ABI Stability & Binary Contract

## 1. Symbol Visibility & Linkage
- Shared libraries (`libgpui_c.so.0.1.0`, `SOVERSION 0`) are compiled with `-fvisibility=hidden`.
- Only public entry points annotated with `GPUI_API` are exported (`__attribute__((visibility("default")))` on ELF/Mach-O, `__declspec(dllexport/dllimport)` on PE/COFF, empty when `GPUI_STATIC` is defined for static library consumers).
- All public headers wrap declarations in `GPUI_EXTERN_C_BEGIN` / `GPUI_EXTERN_C_END` and avoid C-only keywords (e.g. `GPUI_RESTRICT` resolves to `restrict` in C and `__restrict__` in C++). Verified with `g++ -std=c++20 -Wall -Wextra -Werror`.

## 2. Versioning & Layout Guarantees
- Runtime ABI version query: `uint32_t gpui_abi_version(void)` returns `GPUI_ABI_VERSION` (`0x00010000U`, `MAJOR.MINOR.PATCH`).
- Fixed-width C23 underlying types on all public enums (`gpui_status_t : int32_t`, `gpui_backend_kind_t : uint8_t`, `gpui_simd_level_t : uint8_t`, etc.) eliminate compiler-dependent enum width drift across GCC, Clang, and C++.
- Core runtime objects (`gpui_app_t`, `gpui_window_t`, `gpui_renderer_t`, `gpui_layout_engine_t`, `gpui_text_engine_t`, `gpui_entity_store_t`, `gpui_reactive_graph_t`, `gpui_scheduler_t`, `gpui_piece_table_t`) are opaque pointers — internal field layout can evolve without breaking binary compatibility.
- Returned value structs avoid dangling internal pointers (e.g., `gpui_render_stats_t.backend_name` is an inline `char[96]` buffer rather than a borrowed `const char *`).
- Static compile-time assertions verify critical struct/handle widths (`static_assert(sizeof(gpui_handle_t) == 8U)`).

## 3. Calling Convention & Error Handling
- Standard platform C ABI (System V AMD64 / AAPCS64 / Win64).
- Functions returning `gpui_status_t` never longjmp or abort on invalid user input; they return explicit negative error codes (`GPUI_ERR_INVALID_ARG`, `GPUI_ERR_OUT_OF_MEMORY`, `GPUI_ERR_OVERFLOW`, `GPUI_ERR_DEVICE_LOST`, etc.).
- Public library targets do **not** leak `-fPIE` into shared-library objects or internal sanitizer/link flags into downstream CMake `INTERFACE` targets (`cmake/gpui-c.pc.in` declares `Libs.private` for static consumers).
