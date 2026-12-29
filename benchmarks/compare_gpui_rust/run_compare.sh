#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT="${OUT:-$ROOT_DIR/reports/benchmarks/gpui_c_vs_gpui_rust.txt}"
mkdir -p "$(dirname "$OUT")"

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
build="$ROOT_DIR/build/release"
cflags=()
rflags=()
if [[ ${NATIVE:-0} == 1 ]]; then
    build="$ROOT_DIR/build/release-native"
    cflags=(-march=native -mtune=native -funroll-loops)
    rflags=(-C target-cpu=native)
fi
rustc "${rflags[@]}" --edition=2021 -C opt-level=3 -C lto=fat "$ROOT_DIR/benchmarks/compare_gpui_rust/bench_gpui_rust.rs" -o "$work"/bench_gpui_rust
gcc "${cflags[@]}" -std=c2x -O3 -DNDEBUG -I"$ROOT_DIR/include" "$ROOT_DIR/benchmarks/compare_gpui_rust/bench_gpui_c_h2h.c" \
    "$build/libgpui_c.a" -lm -lpthread -ldl -o "$work"/bench_gpui_c_h2h

run_c() {
    "$work"/bench_gpui_c_h2h
    echo ""
    echo "--- Matching GPUI-C Core Benchmarks (same machine, GCC $(gcc -dumpfullversion) -O3 -DNDEBUG) ---"
    "$build/bench_allocators" | grep -E "Arena|Slab|glibc"
    "$build/bench_simd" | grep -E "AVX512|AVX2|Scalar"
    "$build/bench_layout" | grep "100K"
    "$build/bench_virtual_list"
}
runs=${RUNS:-1}
[[ "$runs" =~ ^[1-9][0-9]*$ ]] || exit 2

{
    echo "=== HEAD-TO-HEAD COMPARISON: GPUI-C (ISO C23) vs. Rust reference kernels ($(rustc --version)) ==="
    echo "GCC -O3 ${cflags[*]} / rustc -C opt-level=3 -C lto=fat ${rflags[*]}"
    date -u
    lscpu | grep -E "Model name|CPU\(s\)" | head -n 3 || true
    echo ""
    for ((i=1; i<=runs; ++i)); do
        echo "Round $i of $runs"
        if (( i % 2 )); then
            "$work"/bench_gpui_rust
            run_c
        else
            run_c
            "$work"/bench_gpui_rust
        fi
    done
} 2>&1 | tee "$OUT"
