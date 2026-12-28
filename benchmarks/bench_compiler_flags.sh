#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="$ROOT_DIR/reports/benchmarks/compiler_matrix.txt"
mkdir -p "$(dirname "$OUT")"

{
    echo "=== GPUI-C Compiler & Linker Optimization Matrix ==="
    echo "Date: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo "CPU: $(lscpu | awk -F: '/Model name/{print $2}' | xargs)"
    echo ""
} > "$OUT"

PRESETS=(release-o2 release release-os release-lto release-native release-hardened clang-release)

for p in "${PRESETS[@]}"; do
    echo ">>> Building preset: $p"
    cmake --preset "$p" >/dev/null
    t0=$(date +%s%N)
    cmake --build "$ROOT_DIR/build/$p" --target bench_layout bench_renderer bench_simd -j"$(nproc)" >/dev/null
    t1=$(date +%s%N)
    build_ms=$(( (t1 - t0) / 1000000 ))
    lib_size=$(stat -c%s "$ROOT_DIR/build/$p/libgpui_c.a")
    {
        echo "--- Preset: $p | build_ms=${build_ms}ms | libgpui_c.a=${lib_size} bytes ---"
        "$ROOT_DIR/build/$p/bench_layout" | grep "100K"
        "$ROOT_DIR/build/$p/bench_renderer" | grep -E "1080p 1K quads|DIRTY"
        echo ""
    } >> "$OUT"
done

echo ">>> Building PGO (Generate -> Train on dashboard_app + stress_100k -> Use + LTO)"
rm -rf "$ROOT_DIR/build/pgo-profiles" "$ROOT_DIR/build/release-pgo"
cmake --preset release-pgo-gen >/dev/null
cmake --build "$ROOT_DIR/build/release-pgo" --target dashboard_app stress_100k -j"$(nproc)" >/dev/null
"$ROOT_DIR/build/release-pgo/dashboard_app" /tmp/pgo_train.png >/dev/null
"$ROOT_DIR/build/release-pgo/stress_100k" >/dev/null

cmake --preset release-pgo-use >/dev/null
cmake --build "$ROOT_DIR/build/release-pgo" --target bench_layout bench_renderer -j"$(nproc)" >/dev/null
pgo_size=$(stat -c%s "$ROOT_DIR/build/release-pgo/libgpui_c.a")
{
    echo "--- Preset: release-pgo-use (PGO + LTO, trained on dashboard_app + stress_100k) | libgpui_c.a=${pgo_size} bytes ---"
    "$ROOT_DIR/build/release-pgo/bench_layout" | grep "100K"
    "$ROOT_DIR/build/release-pgo/bench_renderer" | grep -E "1080p 1K quads|DIRTY"
    echo ""
} >> "$OUT"

cat "$OUT"
