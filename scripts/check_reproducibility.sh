#!/usr/bin/env bash
# Two-Directory Clean Reproducibility Proof for GPUI-C WebAssembly (Zero Node.js)
# Builds web-scalar-gsap and web-simd128-gsap twice from two completely distinct
# absolute build paths and verifies bit-for-bit identical SHA-256 digests!
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export SOURCE_DATE_EPOCH="${SOURCE_DATE_EPOCH:-1735400000}"
export LC_ALL=C
export TZ=UTC

DIR_A="/tmp/gpui_repro_alpha_$$"
DIR_B="/tmp/gpui_repro_beta_path_longer_$$"
trap 'rm -rf "$DIR_A" "$DIR_B"' EXIT

build_pair() {
    local base="$1"
    cmake -S "$ROOT_DIR" -B "$base/scalar" -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="$ROOT_DIR/cmake/wasm32-toolchain.cmake" \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS_RELEASE="-O3 -DNDEBUG" \
        -DGPUI_WEB=ON -DGPUI_ENABLE_SIMD128=OFF -DGPUI_ENABLE_GSAP=ON >/dev/null
    cmake --build "$base/scalar" --parallel >/dev/null

    cmake -S "$ROOT_DIR" -B "$base/simd128" -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="$ROOT_DIR/cmake/wasm32-toolchain.cmake" \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS_RELEASE="-O3 -DNDEBUG" \
        -DGPUI_WEB=ON -DGPUI_ENABLE_SIMD128=ON -DGPUI_ENABLE_GSAP=ON >/dev/null
    cmake --build "$base/simd128" --parallel >/dev/null
}

echo ">>> Building clean build A in $DIR_A ..."
build_pair "$DIR_A"
echo ">>> Building clean build B in $DIR_B ..."
build_pair "$DIR_B"

SHA_SA=$(sha256sum "$DIR_A/scalar/gpui-c-scalar.wasm" | awk '{print $1}')
SHA_SB=$(sha256sum "$DIR_B/scalar/gpui-c-scalar.wasm" | awk '{print $1}')
SHA_VA=$(sha256sum "$DIR_A/simd128/gpui-c-simd128.wasm" | awk '{print $1}')
SHA_VB=$(sha256sum "$DIR_B/simd128/gpui-c-simd128.wasm" | awk '{print $1}')

echo "Scalar  A: $SHA_SA"
echo "Scalar  B: $SHA_SB"
echo "SIMD128 A: $SHA_VA"
echo "SIMD128 B: $SHA_VB"

if [ "$SHA_SA" != "$SHA_SB" ] || [ "$SHA_VA" != "$SHA_VB" ]; then
    echo "REPRODUCIBILITY FAIL: hashes differ across distinct build directories!" >&2
    exit 1
fi

mkdir -p "$ROOT_DIR/reports"
cat > "$ROOT_DIR/reports/reproducibility.json" <<JSON
{
  "status": "passed",
  "source_date_epoch": $SOURCE_DATE_EPOCH,
  "dir_a": "$DIR_A",
  "dir_b": "$DIR_B",
  "scalar_wasm_sha256": "$SHA_SA",
  "simd128_wasm_sha256": "$SHA_VA",
  "bit_for_bit_identical": true
}
JSON
echo "REPRODUCIBILITY PASS: bit-for-bit identical WASM binaries across distinct build paths!"
