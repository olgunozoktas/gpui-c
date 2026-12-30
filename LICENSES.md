# Licenses and Attribution

## GPUI-C License
GPUI-C is licensed under the **Apache License, Version 2.0** (`Apache-2.0`).

## Embedded Noto Sans subset

The glyph masks in [ui_font.h](src/text/ui_font.h) come from Noto Sans
Regular 2.004, Copyright 2015 Google LLC. All Rights Reserved.
The [SIL Open Font License 1.1](src/text/ui_font.OFL.txt) covers these
masks. Include the notice with binary distributions. See the
[native packaging checks](ports/README.md) and the digest pinned in
[scripts/generate_ui_font.py](scripts/generate_ui_font.py).

## Reference Projects Inspected
- **zed-industries/gpui**: Apache License, Version 2.0 (`LICENSE-APACHE`, Copyright 2022–2025 Zed Industries, Inc.). Inspected for architectural patterns (hybrid immediate/retained element lifecycle, scene primitive batching, entity slot map). GPUI-C is a clean-room ISO C23 implementation.
- **longbridge/gpui-kit**: Apache License, Version 2.0 (`LICENSE-APACHE`, Copyright 2024–2026 Longbridge). Inspected for layered component design (`base` + `component` + semantic theme tokens + virtualized widgets). GPUI-C is a clean-room ISO C23 implementation.
- **olgunozoktas/antt-polyglot**: Not accessible in this environment (HTTP 403); no source code copied or inspected.

## Runtime & Build Dependencies

| Dependency | Version (VM) | License | Linkage | Required? |
|---|---|---|---|---|
| glibc / libm / libpthread / libdl | Ubuntu 24.04 | LGPL-2.1+ | Dynamic | Required (Linux) |
| FreeType 2 (`freetype2`) | 2.13.2 | FTL / GPL-2.0 | Dynamic | Optional (`GPUI_HAS_FREETYPE`) |
| HarfBuzz (`harfbuzz`) | 8.3.0 | Old MIT | Dynamic | Optional (`GPUI_HAS_HARFBUZZ`) |
| FriBidi (`fribidi`) | 1.0.13 | LGPL-2.1+ | Dynamic | Optional (`GPUI_HAS_FRIBIDI`) |
| Fontconfig (`fontconfig`) | 2.15.0 | MIT-style | Dynamic | Optional (`GPUI_HAS_FONTCONFIG`) |
| libpng (`libpng16`) | 1.6.43 | libpng (permissive) | Dynamic | Optional (`GPUI_HAS_LIBPNG`) |
| libX11 (`x11`) | 1.8.7 | MIT | Dynamic | Optional (`GPUI_HAS_X11`) |
| Vulkan Headers (`vulkan.h`) | 1.3.275 | Apache-2.0 | Dynamic (`dlopen`) | Optional (`GPUI_HAS_VULKAN`) |

## Verification & Development Tools (Not Linked Into Distributables)
- **TLA+ / TLC** (`tla2tools.jar` v1.8.0): MIT License
- **CBMC** (5.95.1): 4-clause BSD License
- **Valgrind** (Memcheck/Cachegrind/Callgrind): GPL-2.0
- **Cppcheck**: GPL-3.0
- **Clang-Tidy** (LLVM 18.1.3): Apache-2.0 with LLVM Exception
- **Hyperfine** (1.18.0): Apache-2.0 / MIT
