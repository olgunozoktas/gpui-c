#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT="$ROOT_DIR/reports/benchmarks/gpui_c_vs_gpui_rust.txt"
mkdir -p "$(dirname "$OUT")"

rustc --edition=2021 -C opt-level=3 -C lto=fat "$ROOT_DIR/benchmarks/compare_gpui_rust/bench_gpui_rust.rs" -o /tmp/bench_gpui_rust
gcc -std=c2x -O3 -DNDEBUG -I"$ROOT_DIR/include" "$ROOT_DIR/benchmarks/compare_gpui_rust/bench_gpui_c_h2h.c" \
    "$ROOT_DIR/build/release/libgpui_c.a" -lm -lpthread -ldl -o /tmp/bench_gpui_c_h2h

{
    echo "=== HEAD-TO-HEAD COMPARISON: GPUI-C (ISO C23) vs. ZED GPUI / RUST (rustc 1.100.0) ==="
    date -u
    lscpu | grep -E "Model name|CPU\(s\)" | head -n 3 || true
    echo ""
    /tmp/bench_gpui_rust
    echo ""
    /tmp/bench_gpui_c_h2h
    echo ""
    echo "--- Matching GPUI-C Core Benchmarks (same machine, GCC 13 -O3 -DNDEBUG) ---"
    "$ROOT_DIR/build/release/bench_allocators" | grep -E "Arena|Slab|glibc"
    "$ROOT_DIR/build/release/bench_simd" | grep -E "AVX512|AVX2|Scalar"
    "$ROOT_DIR/build/release/bench_layout" | grep "100K"
    "$ROOT_DIR/build/release/bench_virtual_list"
} 2>&1 | tee "$OUT"
