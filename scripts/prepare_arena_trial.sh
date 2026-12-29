#!/usr/bin/env bash
# Isolated experimental links. Never copy these into the shipping web package.
set -euo pipefail
mkdir "${3:?new output directory}"
out=$(realpath "$3")
for v in stock compact; do
    root=$(realpath "$1")
    if [[ $v == compact ]]; then root=$(realpath "$2"); fi
    mkdir -p "$out/production/$v" "$out/large/$v"
    for target in scalar simd128; do
        build="$root/web-$target-gsap"
        module="gpui-c-$target.wasm"
        objects="$build/CMakeFiles/gpui_web_module.dir"
        for limit in 268435456 1073741824; do
            dest=production
            if [[ $limit == 1073741824 ]]; then dest=large; fi
            clang --target=wasm32-unknown-unknown -O3 -DNDEBUG -nostdlib \
                -Wl,--no-entry,--gc-sections,--export-dynamic \
                -Wl,--allow-undefined-file=wasm/imports.syms \
                -Wl,--initial-memory=16777216,--max-memory="$limit" \
                "$objects/wasm/wasm_libc.c.obj" "$objects/wasm/gpui_wasm_exports.c.obj" \
                "$objects/examples/animated_dashboard_scene.c.obj" "$build/libgpui_c.a" \
                -o "$out/$dest/$v/$module"
        done
        cmp "$build/$module" "$out/production/$v/$module"
    done
done
