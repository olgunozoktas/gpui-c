#!/usr/bin/env bash
# Builds macOS arm64 and x86_64 slices via CMake and packages an unsigned local Universal 2 .app bundle.
# Must be run on macOS with Xcode / Apple Clang installed.
set -euo pipefail

if [[ "$(uname -s)" != "Darwin" ]]; then
    echo "BLOCKED: macOS AppKit builds require macOS + Xcode SDK (host is $(uname -s))." >&2
    exit 2
fi

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT_APP="${ROOT_DIR}/dist/macos/GPUI-C.app"
GSAP_OPT="${GPUI_ENABLE_GSAP:-ON}"
MIN_MACOS="${GPUI_MACOS_DEPLOYMENT_TARGET:-13.0}"

for ARCH in arm64 x86_64; do
    cmake -S "${ROOT_DIR}" -B "${ROOT_DIR}/build/macos-${ARCH}" -G Ninja \
        -DCMAKE_OSX_ARCHITECTURES="${ARCH}" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET="${MIN_MACOS}" \
        -DCMAKE_BUILD_TYPE=Release \
        -DGPUI_ENABLE_GSAP="${GSAP_OPT}"
    cmake --build "${ROOT_DIR}/build/macos-${ARCH}" --parallel
done

rm -rf "${OUT_APP}"
mkdir -p "${OUT_APP}/Contents/MacOS" "${OUT_APP}/Contents/Resources"
cp "${ROOT_DIR}/build/macos-arm64/ui_font.OFL.txt" "${OUT_APP}/Contents/Resources/"
lipo -create \
    "${ROOT_DIR}/build/macos-arm64/gui_smoke_runner" \
    "${ROOT_DIR}/build/macos-x86_64/gui_smoke_runner" \
    -output "${OUT_APP}/Contents/MacOS/gpui-c"

cat > "${OUT_APP}/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleExecutable</key><string>gpui-c</string>
  <key>CFBundleIdentifier</key><string>io.gpui.c.demo</string>
  <key>CFBundleName</key><string>GPUI-C</string>
  <key>CFBundleVersion</key><string>0.2.0</string>
  <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
PLIST

lipo -info "${OUT_APP}/Contents/MacOS/gpui-c"
otool -L "${OUT_APP}/Contents/MacOS/gpui-c"
echo "[macos] Created unsigned Universal 2 bundle at ${OUT_APP}"
