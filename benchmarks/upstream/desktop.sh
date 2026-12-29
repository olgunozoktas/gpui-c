#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
b=build/release-native
p=benchmarks/upstream
cmake --preset release-native -DGPUI_VK_OFFSCREEN=ON
cmake --build "$b" --target gpui_vk_offscreen test_vk_offscreen --parallel 4
flags=(-std=c23 -march=native -O3 -DNDEBUG -Wall -Wextra -Werror -Iinclude)
for name in window memory text; do
    gcc "${flags[@]}" "$p/$name.c" "$b/libgpui_c.a" $(pkg-config --libs harfbuzz freetype2 fribidi x11 wayland-client libpng fontconfig) -lm -ldl -pthread -o "$b/$name"
done
gcc "${flags[@]}" "$p/observe.c" $(pkg-config --cflags --libs x11) -o "$b/observe"
gcc "${flags[@]}" "$p/raster.c" "$b/libgpui_vk_offscreen.a" "$b/libgpui_c.a" $(pkg-config --libs vulkan libpng) -lm -lpthread -ldl -o "$b/raster"
"$b/test_vk_offscreen"
RUSTFLAGS='-C target-cpu=native' cargo build --locked --release --features desktop --manifest-path "$p/Cargo.toml"
