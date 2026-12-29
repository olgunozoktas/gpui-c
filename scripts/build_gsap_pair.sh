#!/usr/bin/env bash
# Run from GPUI-C with a local GSAP-C repository. No fetch and no active lock edits.
set -euo pipefail
upstream=$(realpath "${1:?GSAP-C repository}")
mkdir "${2:?new output directory}"
out=$(realpath "$2")
old=f234a8d2daaf633b45c752640926923e0777d1fb
new=67721f0c1a167711029aa153795e11fd6d399cbc
versions=(old new)
fixture=benchmarks/bench_gsap_pair.c
if [[ ${3:-} == cache ]]; then
    versions+=(cache)
    fixture=benchmarks/bench_gsap_cache.c
elif [[ $# != 2 ]]; then
    echo "Expected repository, output directory and optionally cache" >&2
    exit 2
fi
for v in "${versions[@]}"; do
    d=$out/$v
    mkdir -p "$d/deps/cache"
    git archive 0072186886c5f094d204f969fc7f8f1268c413e0 | tar -x -C "$d"
    rev=$old
    if [[ $v == new ]]; then
        rev=$new
        sed -i "s/$old/$new/g;s/a8f60d548448a58142807f49699b5aa694fd9dc9f6ff0de8034fe545d31f810e/353e191daf8465e59e904e881730f29db318aa9621c83ab24edbca1b081ecc6b/;s/2.0.0-pinned/2.5.0-candidate/" "$d/deps/manifest.json"
    elif [[ $v == cache ]]; then
        rev=dbd6da181e68a64580318af228b51c7c628762e2
        sed -i "s/$old/$rev/g;s/a8f60d548448a58142807f49699b5aa694fd9dc9f6ff0de8034fe545d31f810e/e6af6862fa3bd398de8b027bb5a64331e1c1d9a42e888707cc069829d8f70d06/;s/2.0.0-pinned/2.6.0-candidate/" "$d/deps/manifest.json"
    fi
    git -C "$upstream" archive --format=tar --prefix="gsap-c-$rev/" "$rev" |
        gzip -n -9 > "$d/deps/cache/gsap-c-$rev.tar.gz"
    (
        cd "$d"
        GPUI_OFFLINE=1 bash scripts/prepare_deps.sh
        bash scripts/verify_deps.sh
        for p in release-gsap web-scalar-gsap web-simd128-gsap; do
            cmake --preset "$p"
            cmake --build "build/$p" -j4
        done
        ctest --test-dir build/release-gsap --output-on-failure
    )
    gcc -std=c23 -DGPUI_HAS_GSAP=1 -O3 -fPIC -shared -I"$d/include" "$fixture" \
        "$d/build/release-gsap/libgpui_c.a" -lm -o "$d/native.so"
    for p in scalar simd128; do
        b=$d/build/web-$p-gsap
        clang --target=wasm32-unknown-unknown -std=c23 -O3 -DGPUI_HAS_GSAP=1 -DGPUI_WEB_BUILD=1 \
            -I"$d/include" -I"$d/wasm/include" -nostdlib -mbulk-memory \
            -Wl,--no-entry,--export=advance_frames,--export=mount_host,--export=finish_host,--export=lifecycle \
            "$fixture" "$b/CMakeFiles/gpui_web_module.dir/wasm/wasm_libc.c.obj" \
            "$b/libgpui_c.a" -o "$d/$p.wasm"
    done
done
