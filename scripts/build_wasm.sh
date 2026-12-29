#!/usr/bin/env bash
# Node-free WebAssembly builder wrapper — delegates to audited CMake presets.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

GPUI_OFFLINE=1 ./scripts/prepare_deps.sh
./scripts/verify_deps.sh
cmake --preset web-scalar-gsap
cmake --build --preset web-scalar-gsap --parallel
cmake --preset web-simd128-gsap
cmake --build --preset web-simd128-gsap --parallel
cmake --build --preset web-scalar-gsap --target web_package
cmake --build --preset web-scalar-gsap --target web_verify
ls -lh dist/web-gsap
