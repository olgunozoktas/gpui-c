#!/usr/bin/env bash
# GPUI-C Cross-Platform Environment Doctor (Read-Only — Zero Silent Installations)
# Distinguishes build capability from execution capability per target.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
HOST_OS="$(uname -s)"
HOST_ARCH="$(uname -m)"

has_cmd() { command -v "$1" >/dev/null 2>&1; }
ver_or_missing() {
    if has_cmd "$1"; then
        "$1" "${2:---version}" 2>&1 | head -n 1
    else
        echo "MISSING"
    fi
}

echo "=================================================================="
echo " GPUI-C Local Environment Doctor (Read-Only Capability Check)"
echo "=================================================================="
echo "Host OS            : ${HOST_OS}"
echo "Host Process Arch  : ${HOST_ARCH}"
echo "Repository Root    : <repo> (validated: $(test -f "${ROOT_DIR}/CMakeLists.txt" && echo OK || echo MISSING))"
echo ""
echo "--- Core Toolchain (Node-Free Closure) ---"
printf "  %-24s : %s\n" "cmake" "$(ver_or_missing cmake)"
printf "  %-24s : %s\n" "ninja" "$(ver_or_missing ninja)"
printf "  %-24s : %s\n" "gcc" "$(ver_or_missing gcc)"
printf "  %-24s : %s\n" "clang / clang-18" "$(has_cmd clang-18 && ver_or_missing clang-18 || ver_or_missing clang)"
printf "  %-24s : %s\n" "wasm-ld / wasm-ld-18" "$(has_cmd wasm-ld-18 && ver_or_missing wasm-ld-18 || ver_or_missing wasm-ld)"
printf "  %-24s : %s\n" "python3" "$(ver_or_missing python3)"
printf "  %-24s : %s\n" "pkg-config" "$(ver_or_missing pkg-config)"
printf "  %-24s : %s\n" "docker" "$(ver_or_missing docker)"
echo ""
echo "--- Target Build vs. Execution Capability Matrix ---"

# Linux native
if [[ "${HOST_OS}" == "Linux" ]] && has_cmd cmake && has_cmd ninja && (has_cmd gcc || has_cmd clang); then
    LIN_BUILD="READY"
    LIN_EXEC="READY (headless$(has_cmd xvfb-run && echo ', Xvfb X11')$(has_cmd weston && echo ', headless Weston Wayland'))"
else
    LIN_BUILD="BLOCKED (non-Linux host; use Docker)"
    LIN_EXEC="BLOCKED (non-Linux host; use Docker)"
fi

# Linux ARM64
if [[ "${HOST_OS}" == "Linux" && "${HOST_ARCH}" == "aarch64" ]]; then
    ARM_BUILD="READY (native aarch64)"
    ARM_EXEC="READY (native aarch64)"
elif [[ "${HOST_OS}" == "Linux" ]] && has_cmd aarch64-linux-gnu-gcc; then
    ARM_BUILD="READY (cross aarch64-linux-gnu-gcc)"
    ARM_EXEC="$(has_cmd qemu-aarch64-static && echo 'EMULATED (qemu-aarch64-static functional only)' || echo 'PENDING (no qemu-aarch64-static)')"
else
    ARM_BUILD="BLOCKED (install gcc-aarch64-linux-gnu or use Docker arm64-test)"
    ARM_EXEC="BLOCKED"
fi

# Windows
if [[ "${HOST_OS}" == "Linux" ]] && has_cmd x86_64-w64-mingw32-gcc; then
    WIN_BUILD="PARTIAL (MinGW-w64 x86_64 PE32+ cross-compile only)"
    WIN_EXEC="BLOCKED (requires native Windows x64 / ARM64 host)"
else
    WIN_BUILD="BLOCKED (run tools/doctor.ps1 on Windows)"
    WIN_EXEC="BLOCKED (requires native Windows x64 / ARM64 host)"
fi

# macOS & iOS/iPadOS
if [[ "${HOST_OS}" == "Darwin" ]] && has_cmd xcodebuild; then
    MAC_BUILD="READY (Xcode / Apple Clang)"
    MAC_EXEC="READY (native ${HOST_ARCH})"
    IOS_BUILD="READY (iphoneos + iphonesimulator)"
    IOS_EXEC="$(has_cmd xcrun && echo 'READY (xcrun simctl available)' || echo 'BLOCKED')"
else
    MAC_BUILD="BLOCKED (requires macOS + Xcode)"
    MAC_EXEC="BLOCKED (requires macOS host)"
    IOS_BUILD="BLOCKED (requires macOS + Xcode)"
    IOS_EXEC="BLOCKED (requires macOS + iOS Simulator)"
fi

# Android
SDK_ROOT="${ANDROID_SDK_ROOT:-${ANDROID_HOME:-}}"
if [[ -n "${SDK_ROOT}" && -d "${SDK_ROOT}/ndk" ]]; then
    AND_BUILD="READY (NDK found under ANDROID_SDK_ROOT)"
    AND_EXEC="$(test -e /dev/kvm && echo 'READY (KVM available)' || echo 'SOFTWARE_ONLY_OR_PENDING (no /dev/kvm)')"
else
    AND_BUILD="BLOCKED (set ANDROID_SDK_ROOT with licensed SDK+NDK)"
    AND_EXEC="BLOCKED (no ANDROID_SDK_ROOT / emulator)"
fi

# WebAssembly
if (has_cmd clang-18 || has_cmd clang) && (has_cmd wasm-ld-18 || has_cmd wasm-ld) && has_cmd python3; then
    WEB_BUILD="READY (Node-free clang wasm32)"
    WEB_EXEC="READY (static serve_static.py under /gpui-c/)"
else
    WEB_BUILD="BLOCKED (requires clang-18 + wasm-ld-18 + python3)"
    WEB_EXEC="BLOCKED"
fi

# Docker
if has_cmd docker && docker info >/dev/null 2>&1; then
    DOC_STATUS="READY ($(docker info --format '{{.ServerVersion}}' 2>/dev/null || echo ok))"
else
    DOC_STATUS="BLOCKED (Docker daemon unavailable)"
fi

printf "  %-18s | Build: %-45s | Exec: %s\n" "Linux x86_64" "${LIN_BUILD}" "${LIN_EXEC}"
printf "  %-18s | Build: %-45s | Exec: %s\n" "Linux ARM64" "${ARM_BUILD}" "${ARM_EXEC}"
printf "  %-18s | Build: %-45s | Exec: %s\n" "Windows" "${WIN_BUILD}" "${WIN_EXEC}"
printf "  %-18s | Build: %-45s | Exec: %s\n" "macOS" "${MAC_BUILD}" "${MAC_EXEC}"
printf "  %-18s | Build: %-45s | Exec: %s\n" "Android" "${AND_BUILD}" "${AND_EXEC}"
printf "  %-18s | Build: %-45s | Exec: %s\n" "iOS / iPadOS" "${IOS_BUILD}" "${IOS_EXEC}"
printf "  %-18s | Build: %-45s | Exec: %s\n" "WebAssembly" "${WEB_BUILD}" "${WEB_EXEC}"
printf "  %-18s | Status: %s\n" "Docker Engine" "${DOC_STATUS}"
echo ""
echo "Next step: run ./tools/verify.sh <linux|macos|android-emulator|ios-simulator|ipad-simulator|docker>"
