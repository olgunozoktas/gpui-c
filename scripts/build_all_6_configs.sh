#!/usr/bin/env bash
# Single clean-build wrapper building & verifying ALL 6 GPUI-C configurations
# (Native GSAP OFF/ON, Web Scalar GSAP OFF/ON, Web SIMD128 GSAP OFF/ON)
# with ZERO Node.js and ZERO network access after offline prepare_deps.sh.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export SOURCE_DATE_EPOCH="${SOURCE_DATE_EPOCH:-1735400000}"
export LC_ALL=C
export TZ=UTC

cd "$ROOT_DIR"

echo ">>> [0/6] Offline dependency verification..."
GPUI_OFFLINE=1 ./scripts/prepare_deps.sh
./scripts/verify_deps.sh

echo ">>> [1/6] Native Release (GSAP=OFF)..."
cmake --preset release
cmake --build --preset release --parallel
ctest --test-dir build/release --output-on-failure
./build/release/animated_dashboard

echo ">>> [2/6] Native Release (GSAP=ON)..."
cmake --preset release-gsap
cmake --build --preset release-gsap --parallel
ctest --test-dir build/release-gsap --output-on-failure
./build/release-gsap/animated_dashboard

echo ">>> [3/6] WebAssembly Scalar (GSAP=OFF)..."
cmake --preset web-scalar
cmake --build --preset web-scalar --parallel

echo ">>> [4/6] WebAssembly SIMD128 (GSAP=OFF)..."
cmake --preset web-simd128
cmake --build --preset web-simd128 --parallel
cmake --build --preset web-scalar --target web_package
cmake --build --preset web-scalar --target web_verify

echo ">>> [5/6] WebAssembly Scalar (GSAP=ON)..."
cmake --preset web-scalar-gsap
cmake --build --preset web-scalar-gsap --parallel

echo ">>> [6/6] WebAssembly SIMD128 (GSAP=ON)..."
cmake --preset web-simd128-gsap
cmake --build --preset web-simd128-gsap --parallel
cmake --build --preset web-scalar-gsap --target web_package
cmake --build --preset web-scalar-gsap --target web_verify

echo ">>> ALL 6 CONFIGURATIONS BUILT AND VERIFIED SUCCESSFULLY (ZERO NODE.JS)."
