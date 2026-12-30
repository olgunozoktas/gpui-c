#!/usr/bin/env bash
# Builds separate iphoneos (arm64) and iphonesimulator (arm64 + x86_64) static libraries
# and packages them as GpuiC.xcframework with public headers.
# NEVER combines device and simulator slices with lipo.
# Must be run on macOS with Xcode installed.
set -euo pipefail

if [[ "$(uname -s)" != "Darwin" ]]; then
    echo "BLOCKED: iOS/iPadOS XCFramework builds require macOS + Xcode SDK (host is $(uname -s))." >&2
    exit 2
fi
command -v xcodebuild >/dev/null 2>&1 || { echo "BLOCKED: xcodebuild not found." >&2; exit 2; }

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT_DIR="${ROOT_DIR}/dist/ios"
GSAP_OPT="${GPUI_ENABLE_GSAP:-ON}"
MIN_IOS="${GPUI_IOS_DEPLOYMENT_TARGET:-16.0}"

rm -rf "${ROOT_DIR}/build/ios-device" "${ROOT_DIR}/build/ios-sim" "${OUT_DIR}"
mkdir -p "${OUT_DIR}"

# 1. iphoneos arm64 slice (compile check / unsigned library; no distribution credentials required)
cmake -S "${ROOT_DIR}" -B "${ROOT_DIR}/build/ios-device" -G Ninja \
    -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OBJC_FLAGS="-std=c2x" \
    -DCMAKE_OSX_SYSROOT=iphoneos \
    -DCMAKE_OSX_ARCHITECTURES=arm64 \
    -DCMAKE_OSX_DEPLOYMENT_TARGET="${MIN_IOS}" \
    -DCMAKE_BUILD_TYPE=Release \
    -DGPUI_BUILD_SHARED=OFF -DGPUI_BUILD_TESTS=OFF -DGPUI_BUILD_BENCHMARKS=OFF -DGPUI_BUILD_EXAMPLES=OFF \
    -DGPUI_ENABLE_GSAP="${GSAP_OPT}"
cmake --build "${ROOT_DIR}/build/ios-device" --target gpui_c_static --parallel

# 2. iphonesimulator slice (arm64 + x86_64)
# Use a separate source list per ISA. Only merge libraries for the same SDK.
for arch in arm64 x86_64; do
    cmake -S "${ROOT_DIR}" -B "${ROOT_DIR}/build/ios-sim/${arch}" -G Ninja \
        -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OBJC_FLAGS="-std=c2x" \
        -DCMAKE_OSX_SYSROOT=iphonesimulator \
        -DCMAKE_OSX_ARCHITECTURES="${arch}" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET="${MIN_IOS}" \
        -DCMAKE_BUILD_TYPE=Release \
        -DGPUI_BUILD_SHARED=OFF -DGPUI_BUILD_TESTS=OFF -DGPUI_BUILD_BENCHMARKS=OFF -DGPUI_BUILD_EXAMPLES=OFF \
        -DGPUI_ENABLE_GSAP="${GSAP_OPT}"
    cmake --build "${ROOT_DIR}/build/ios-sim/${arch}" --target gpui_c_static --parallel
    # Packaging an archive alone does not resolve the dispatch table.
    xcrun --sdk iphonesimulator clang -fobjc-arc -std=c2x \
        -target "${arch}-apple-ios${MIN_IOS}-simulator" \
        -isysroot "$(xcrun --sdk iphonesimulator --show-sdk-path)" \
        -I"${ROOT_DIR}/include" -I"${ROOT_DIR}/examples" \
        "${ROOT_DIR}/ports/ios/GpuiAccount.m" "${ROOT_DIR}/examples/account.c" \
        "${ROOT_DIR}/build/ios-sim/${arch}/libgpui_c.a" \
        -framework UIKit -framework CoreGraphics -framework Foundation -framework QuartzCore \
        -o "${ROOT_DIR}/build/ios-sim/${arch}/Account"
done
xcrun lipo -create "${ROOT_DIR}"/build/ios-sim/{arm64,x86_64}/libgpui_c.a \
    -output "${ROOT_DIR}/build/ios-sim/libgpui_c.a"

# The sample is outside the static library. Check its UIKit bridge with ARC.
xcrun --sdk iphonesimulator clang -fsyntax-only -fobjc-arc -std=c2x \
    -target "arm64-apple-ios${MIN_IOS}-simulator" \
    -isysroot "$(xcrun --sdk iphonesimulator --show-sdk-path)" \
    -I"${ROOT_DIR}/include" -I"${ROOT_DIR}/examples" \
    "${ROOT_DIR}/ports/ios/GpuiAppDelegate.m" \
    "${ROOT_DIR}/ports/ios/GpuiAccount.m"

# 3. Package XCFramework cleanly (device and simulator remain separate slices)
xcodebuild -create-xcframework \
    -library "${ROOT_DIR}/build/ios-device/libgpui_c.a" -headers "${ROOT_DIR}/include" \
    -library "${ROOT_DIR}/build/ios-sim/libgpui_c.a" -headers "${ROOT_DIR}/include" \
    -output "${OUT_DIR}/GpuiC.xcframework"

cp "${ROOT_DIR}/build/ios-device/ui_font.OFL.txt" "${OUT_DIR}/GpuiC.xcframework/"
echo "[ios] Add GpuiC.xcframework/ui_font.OFL.txt to the app target's Copy Bundle Resources phase."
echo "[ios] Created ${OUT_DIR}/GpuiC.xcframework (iphoneos arm64 + iphonesimulator arm64/x86_64)"
