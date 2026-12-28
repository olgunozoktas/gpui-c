# GPUI-C Dependencies & Toolchain Versions

All dependencies inspected and pinned to the exact Ubuntu 24.04 LTS system versions verified in this environment.

## Build & Verification Toolchain

| Tool | Version Verified | Role |
|---|---|---|
| GCC (`gcc`, `g++`) | 13.3.0 | Primary C23 (`-std=c2x`) compiler, ASan/UBSan/LSan, TSan, LTO, PGO, C++20 header check |
| Clang (`clang`, `clang++`, `clang-tidy`) | 18.1.3 | Secondary C23 (`-std=c23`) compiler, ThinLTO, Clang ASan/UBSan, static analysis |
| CMake | 3.28.3 | Modern preset-driven build & CTest orchestration |
| Ninja | 1.11.1 | Parallel incremental build generator |
| Valgrind | 3.22.0 | Memcheck (`--fair-sched=yes --leak-check=full`) & Cachegrind profiling |
| Cppcheck | 2.13.0 | Static analysis (`-Dnullptr=NULL`) |
| CBMC | 5.95.1 | C bounded model checking (MiniSat 2.2.1) |
| TLA+ Tools (`tla2tools.jar`) | v1.8.0 (OpenJDK 21) | Formal state-machine model checking (`specs/tla/`) |

## Runtime C Library Dependencies

| Library | CMake Toggle | License | Purpose |
|---|---|---|---|
| `libc` / `libm` / `libpthread` / `libdl` | Required | LGPL-2.1+ (glibc) | ISO C23 runtime, POSIX threads, `mmap`/`mprotect`, dynamic `dlopen` |
| FreeType2 (`freetype2`) | `GPUI_ENABLE_FREETYPE` (default ON) | FTL / GPL-2.0 | Glyph outline loading & `FT_PIXEL_MODE_GRAY` rasterization |
| HarfBuzz (`harfbuzz`) | `GPUI_ENABLE_HARFBUZZ` (default ON) | MIT | OpenType text shaping, kerning, ligatures |
| FriBidi (`fribidi`) | `GPUI_ENABLE_FRIBIDI` (default ON) | LGPL-2.1+ | Unicode Bidirectional Algorithm (RTL/LTR) |
| Fontconfig (`fontconfig`) | `GPUI_ENABLE_FONTCONFIG` (default ON) | MIT | System font discovery |
| libpng (`libpng`) | `GPUI_ENABLE_LIBPNG` (default ON) | libpng license | Golden PNG screenshot export |
| libX11 (`x11`) | `GPUI_ENABLE_X11` (default ON) | MIT | Optional native Linux X11 windowing bridge |
| Vulkan Headers (`vulkan/vulkan.h`) | `GPUI_ENABLE_VULKAN` (default ON) | Apache-2.0 | Compile-time structs for dynamic `dlopen("libvulkan.so.1")` probe (zero link-time driver dependency) |

All optional dependencies compile out cleanly with portable fallbacks when disabled via CMake cache options.
