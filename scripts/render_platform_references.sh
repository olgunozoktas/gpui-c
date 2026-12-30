#!/usr/bin/env bash
# Linux headless C references only. Requires a C23 compiler and ImageMagick.
# cmake -S . -B build/reference -DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=TRUE -DGPUI_ENABLE_GSAP=OFF
# cmake --build build/reference --target gui_smoke_runner
# bash scripts/render_platform_references.sh build/reference
set -eu
cd "$(dirname "$0")/.."
build=${1:-build/reference}
tmp=$(mktemp -d)
trap 'rm -f "$tmp/tablet.c" "$tmp/tablet" "$tmp/tablet.ppm" "$tmp/mac.ppm"; rmdir "$tmp"' EXIT

# Keep the runner's animation sequence. Change only the tablet viewport and theme.
sed -e 's/\.width = 800U/.width = 1024U/' \
    -e 's/\.height = 500U/.height = 768U/' \
    -e '/gpui_window_set_render_cb/i\    dash.dark_mode = false;' \
    -e 's/0xFF0C0E13U/dash.theme_light.bg_canvas/g' \
    examples/gui_smoke_runner.c > "$tmp/tablet.c"
"${CC:-cc}" -std=c23 -Iinclude -Iexamples "$tmp/tablet.c" \
    examples/animated_dashboard_scene.c "$build/libgpui_c.a" -lm -ldl -o "$tmp/tablet"

"$tmp/tablet" --platform headless --screenshot "$tmp/tablet.ppm"
"$build/gui_smoke_runner" --platform headless --screenshot "$tmp/mac.ppm"
test "$(identify -format '%wx%h' "$tmp/tablet.ppm")" = 1024x768
test "$(identify -format '%wx%h' "$tmp/mac.ppm")" = 800x500
for name in tablet mac; do
    convert "$tmp/$name.ppm" -strip "docs/platform-$name.png"
done
