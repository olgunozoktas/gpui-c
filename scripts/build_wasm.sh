#!/usr/bin/env bash
# Zero-Node.js, Zero-Emscripten standalone WebAssembly builder for GPUI-C
# Requires ONLY: clang (with wasm32 target) + lld (wasm-ld)
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT_DIR="$ROOT_DIR/wasm/dist"
mkdir -p "$OUT_DIR"

CLANG="${CLANG:-clang}"
if command -v clang-18 >/dev/null 2>&1; then
    CLANG="clang-18"
fi

SOURCES=(
    "$ROOT_DIR/wasm/wasm_libc.c"
    "$ROOT_DIR/wasm/gpui_wasm_exports.c"
    "$ROOT_DIR/src/core/error.c"
    "$ROOT_DIR/src/core/memory.c"
    "$ROOT_DIR/src/core/handle.c"
    "$ROOT_DIR/src/core/intern.c"
    "$ROOT_DIR/src/core/collections.c"
    "$ROOT_DIR/src/simd/simd_scalar.c"
    "$ROOT_DIR/src/simd/simd_dispatch.c"
    "$ROOT_DIR/src/reactive/entity_store.c"
    "$ROOT_DIR/src/reactive/reactive_graph.c"
    "$ROOT_DIR/src/layout/layout_engine.c"
    "$ROOT_DIR/src/text/piece_table.c"
    "$ROOT_DIR/src/text/text_engine.c"
    "$ROOT_DIR/src/scene/scene.c"
    "$ROOT_DIR/src/scene/spatial_index.c"
    "$ROOT_DIR/src/renderer/sw_renderer.c"
    "$ROOT_DIR/src/renderer/vk_renderer.c"
    "$ROOT_DIR/src/platform/platform_headless.c"
    "$ROOT_DIR/src/platform/platform_x11.c"
    "$ROOT_DIR/src/platform/scheduler.c"
    "$ROOT_DIR/src/app/event.c"
    "$ROOT_DIR/src/app/animation.c"
    "$ROOT_DIR/src/app/app.c"
    "$ROOT_DIR/src/kit/theme.c"
    "$ROOT_DIR/src/kit/a11y.c"
    "$ROOT_DIR/src/kit/widgets.c"
    "$ROOT_DIR/src/kit/virtual_list.c"
    "$ROOT_DIR/src/kit/table.c"
    "$ROOT_DIR/src/kit/editor.c"
    "$ROOT_DIR/src/kit/dock.c"
)

COMMON_FLAGS=(
    --target=wasm32-unknown-unknown
    -std=c23
    -O3
    -DNDEBUG
    -nostdlib
    -DGPUI_BUILDING_LIBRARY=1
    -DGPUI_HAS_FREETYPE=0
    -DGPUI_HAS_HARFBUZZ=0
    -DGPUI_HAS_FRIBIDI=0
    -DGPUI_HAS_FONTCONFIG=0
    -DGPUI_HAS_LIBPNG=0
    -DGPUI_HAS_X11=0
    -DGPUI_HAS_VULKAN=0
    -I"$ROOT_DIR/wasm/include"
    -I"$ROOT_DIR/include"
    -I"$ROOT_DIR/src"
    -fvisibility=hidden
    -ffunction-sections
    -fdata-sections
    -Wall -Wextra -Wshadow -Wstrict-prototypes -Wmissing-prototypes -Wundef
    -Wl,--no-entry
    -Wl,--gc-sections
    -Wl,--export-dynamic
    -Wl,--allow-undefined-file="$ROOT_DIR/wasm/imports.syms"
    -Wl,--initial-memory=16777216
    -Wl,--max-memory=268435456
)

echo ">>> Building standalone WASM Scalar ($OUT_DIR/gpui-c-scalar.wasm)..."
"$CLANG" "${COMMON_FLAGS[@]}" "${SOURCES[@]}" -o "$OUT_DIR/gpui-c-scalar.wasm"

echo ">>> Building standalone WASM SIMD128 ($OUT_DIR/gpui-c-simd128.wasm)..."
"$CLANG" "${COMMON_FLAGS[@]}" -msimd128 "${SOURCES[@]}" "$ROOT_DIR/src/simd/simd_wasm.c" -o "$OUT_DIR/gpui-c-simd128.wasm"

cp "$ROOT_DIR/wasm/gpui-c.js" "$OUT_DIR/gpui-c.js"
cp "$ROOT_DIR/wasm/gpui-c.d.ts" "$OUT_DIR/gpui-c.d.ts"

echo ">>> Build complete (ZERO Node.js / ZERO npm / ZERO Emscripten):"
ls -lh "$OUT_DIR"
