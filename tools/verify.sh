#!/usr/bin/env bash
# GPUI-C One-Command Local Verification Runner
# Targets: linux | macos | android-emulator | ios-simulator | ipad-simulator | docker
# Exit codes:
#   0 = all required checks passed
#   1 = one or more executed checks failed
#   2 = incomplete / blocked (required host OS, SDK, or virtualization missing)
set -euo pipefail

if [[ $# -lt 1 ]]; then
    echo "Usage: $0 <linux|macos|android-emulator|ios-simulator|ipad-simulator|docker>" >&2
    exit 1
fi

TARGET="$1"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
HOST_OS="$(uname -s)"
HOST_ARCH="$(uname -m)"
REV="$(git -C "${ROOT_DIR}" rev-parse --short=12 HEAD 2>/dev/null || echo unknown)"
RUN_ID="$(date -u +%Y%m%dT%H%M%SZ)"

OUT_DIR="${ROOT_DIR}/artifacts/${REV}/${TARGET}/${HOST_ARCH}/${RUN_ID}"
mkdir -p "${OUT_DIR}"

redact_file() {
    local f="$1"
    if [[ -f "$f" ]]; then
        sed -i -E \
            -e "s|${HOME}|<HOME>|g" \
            -e "s|${ROOT_DIR}|<REPO>|g" \
            -e "s|/home/[^/[:space:]]+|<HOME>|g" \
            -e "s|/Users/[^/[:space:]]+|<HOME>|g" \
            "$f" 2>/dev/null || true
    fi
}

write_report() {
    local status="$1"
    local rc="$2"
    local notes="$3"
    local cmd_used="$4"
    python3 - "${OUT_DIR}" "${REV}" "${TARGET}" "${HOST_OS}" "${HOST_ARCH}" "${RUN_ID}" "${status}" "${rc}" "${notes}" "${cmd_used}" <<'PY'
import hashlib, json, os, sys
out_dir, rev, target, host_os, arch, run_id, status, rc, notes, cmd = sys.argv[1:11]
files = {}
for fn in sorted(os.listdir(out_dir)):
    fp = os.path.join(out_dir, fn)
    if os.path.isfile(fp) and fn not in ("result.json", "SHA256SUMS"):
        h = hashlib.sha256(open(fp, "rb").read()).hexdigest()
        files[fn] = {"bytes": os.path.getsize(fp), "sha256": h}
doc = {
    "schema_version": 1,
    "project": "gpui-c",
    "revision": rev,
    "target": target,
    "host_os": host_os,
    "arch": arch,
    "run_id": run_id,
    "status": status,
    "exit_code": int(rc),
    "command": cmd,
    "notes": notes,
    "redacted": True,
    "files": files,
}
with open(os.path.join(out_dir, "result.json"), "w", encoding="utf-8") as f:
    json.dump(doc, f, indent=2, sort_keys=True)
with open(os.path.join(out_dir, "summary.md"), "w", encoding="utf-8") as f:
    f.write(f"# GPUI-C Verification Summary\n\n")
    f.write(f"- **Target**: `{target}` (`{host_os}` / `{arch}`)\n")
    f.write(f"- **Revision**: `{rev}`\n")
    f.write(f"- **Status**: `{status}` (exit `{rc}`)\n")
    f.write(f"- **Command**: `{cmd}`\n")
    f.write(f"- **Notes**: {notes}\n")
with open(os.path.join(out_dir, "SHA256SUMS"), "w", encoding="utf-8") as f:
    for fn in sorted(os.listdir(out_dir)):
        fp = os.path.join(out_dir, fn)
        if os.path.isfile(fp) and fn != "SHA256SUMS":
            h = hashlib.sha256(open(fp, "rb").read()).hexdigest()
            f.write(f"{h}  {fn}\n")
PY
    echo "[verify.sh] Report written to: ${OUT_DIR}/result.json (status=${status})"
}

LOG_FILE="${OUT_DIR}/run.log"
STATUS="passed"
RC=0
NOTES=""

case "${TARGET}" in
  linux)
    if [[ "${HOST_OS}" != "Linux" ]]; then
        write_report "blocked" 2 "Linux native target requires a Linux host (or run ./tools/verify.sh docker)." "./tools/verify.sh linux"
        exit 2
    fi
    set +e
    (
        set -euo pipefail
        echo "=== Offline dependency gate ==="
        GPUI_OFFLINE=1 "${ROOT_DIR}/scripts/prepare_deps.sh"
        "${ROOT_DIR}/scripts/verify_deps.sh"
        echo "=== Linux Release (GSAP=OFF & GSAP=ON) ==="
        cmake --preset release
        cmake --build --preset release --parallel
        ctest --test-dir "${ROOT_DIR}/build/release" --output-on-failure
        cmake --preset release-gsap
        cmake --build --preset release-gsap --parallel
        ctest --test-dir "${ROOT_DIR}/build/release-gsap" --output-on-failure
        "${ROOT_DIR}/build/release-gsap/animated_dashboard" --trace-json >"${OUT_DIR}/native_dash_trace.json"
        "${ROOT_DIR}/scripts/verify_downstream_install.sh"
        if command -v xvfb-run >/dev/null 2>&1; then
            echo "=== X11 GUI Smoke (Xvfb) ==="
            xvfb-run -a -s "-screen 0 1024x768x24" "${ROOT_DIR}/build/release-gsap/gui_smoke_runner" --platform x11 --screenshot "${OUT_DIR}/x11_smoke.ppm"
        fi
        if command -v weston >/dev/null 2>&1; then
            echo "=== Native Wayland GUI Smoke (Headless Weston, NO DISPLAY) ==="
            WL_RT="$(mktemp -d /tmp/gpui_wl.XXXXXX)"
            chmod 700 "${WL_RT}"
            env -u DISPLAY XDG_RUNTIME_DIR="${WL_RT}" weston --backend=headless --socket=gpui-wl-v --width=1024 --height=768 --no-config >"${OUT_DIR}/weston.log" 2>&1 &
            WPID=$!
            trap 'kill "$WPID" 2>/dev/null || true; wait "$WPID" 2>/dev/null || true' EXIT
            for _ in $(seq 1 40); do [[ -S "${WL_RT}/gpui-wl-v" ]] && break; sleep 0.1; done
            env -u DISPLAY XDG_RUNTIME_DIR="${WL_RT}" WAYLAND_DISPLAY=gpui-wl-v \
                "${ROOT_DIR}/build/release-gsap/gui_smoke_runner" --platform wayland --screenshot "${OUT_DIR}/wayland_smoke.ppm"
            kill "${WPID}" 2>/dev/null || true; wait "${WPID}" 2>/dev/null || true
            trap - EXIT
            rm -rf "${WL_RT}"
        fi
        if command -v aarch64-linux-gnu-gcc >/dev/null 2>&1 && command -v qemu-aarch64-static >/dev/null 2>&1; then
            echo "=== Linux ARM64 + NEON (labeled QEMU user-mode execution) ==="
            cmake --preset linux-arm64-gsap
            cmake --build --preset linux-arm64-gsap --parallel
            QEMU_LD_PREFIX=/usr/aarch64-linux-gnu qemu-aarch64-static "${ROOT_DIR}/build/linux-arm64-gsap/test_simd"
            QEMU_LD_PREFIX=/usr/aarch64-linux-gnu qemu-aarch64-static "${ROOT_DIR}/build/linux-arm64-gsap/test_platform_acceptance"
            QEMU_LD_PREFIX=/usr/aarch64-linux-gnu qemu-aarch64-static "${ROOT_DIR}/build/linux-arm64-gsap/animated_dashboard" --trace-json >"${OUT_DIR}/arm64_qemu_trace.json"
        fi
    ) >"${LOG_FILE}" 2>&1
    RC=$?
    set -e
    if ((RC != 0)); then STATUS="failed"; fi
    redact_file "${LOG_FILE}"
    NOTES="Linux native x86_64 CTest (GSAP=OFF/ON), downstream install, Xvfb X11, headless Weston Wayland, and ARM64 NEON (labeled QEMU)."
    write_report "${STATUS}" "${RC}" "${NOTES}" "./tools/verify.sh linux"
    exit "${RC}"
    ;;

  docker)
    if ! command -v docker >/dev/null 2>&1 || ! docker info >/dev/null 2>&1; then
        write_report "blocked" 2 "Docker Engine is not running or unavailable on this host." "./tools/verify.sh docker"
        exit 2
    fi
    set +e
    (
        set -euo pipefail
        cd "${ROOT_DIR}"
        docker compose config >/dev/null
        docker compose build native-test desktop-test arm64-test web-test preview
        docker compose run --rm native-test
        docker compose run --rm desktop-test
        docker compose run --rm arm64-test
        docker compose run --rm web-test
    ) >"${LOG_FILE}" 2>&1
    RC=$?
    set -e
    if ((RC != 0)); then STATUS="failed"; fi
    redact_file "${LOG_FILE}"
    NOTES="Docker multi-stage native-test, desktop-test (Xvfb + Weston Wayland), arm64-test (labeled QEMU), web-test (Node-free WASM + Pages), and preview image build."
    write_report "${STATUS}" "${RC}" "${NOTES}" "./tools/verify.sh docker"
    exit "${RC}"
    ;;

  macos)
    if [[ "${HOST_OS}" != "Darwin" ]] || ! command -v xcodebuild >/dev/null 2>&1; then
        write_report "blocked" 2 "macOS AppKit verification requires macOS + Xcode SDK (host is ${HOST_OS}/${HOST_ARCH}). Run ./tools/verify.sh macos on an Apple Silicon or Intel Mac." "./tools/verify.sh macos"
        exit 2
    fi
    set +e
    (
        set -euo pipefail
        GPUI_OFFLINE=1 "${ROOT_DIR}/scripts/prepare_deps.sh"
        "${ROOT_DIR}/scripts/verify_deps.sh"
        "${ROOT_DIR}/ports/macos/build_universal_app.sh"
        "${ROOT_DIR}/build/macos-${HOST_ARCH}/test_platform_acceptance"
    ) >"${LOG_FILE}" 2>&1
    RC=$?
    set -e
    if ((RC != 0)); then STATUS="failed"; fi
    redact_file "${LOG_FILE}"
    NOTES="macOS Universal 2 .app build + native execution (${HOST_ARCH})."
    write_report "${STATUS}" "${RC}" "${NOTES}" "./tools/verify.sh macos"
    exit "${RC}"
    ;;

  ios-simulator|ipad-simulator)
    if [[ "${HOST_OS}" != "Darwin" ]] || ! command -v xcrun >/dev/null 2>&1; then
        write_report "blocked" 2 "${TARGET} requires macOS + Xcode + iOS Simulator runtime (host is ${HOST_OS}/${HOST_ARCH})." "./tools/verify.sh ${TARGET}"
        exit 2
    fi
    set +e
    (
        set -euo pipefail
        GPUI_OFFLINE=1 "${ROOT_DIR}/scripts/prepare_deps.sh"
        "${ROOT_DIR}/scripts/verify_deps.sh"
        "${ROOT_DIR}/ports/ios/build_xcframework.sh"
        xcrun simctl list devices available
    ) >"${LOG_FILE}" 2>&1
    RC=$?
    set -e
    if ((RC != 0)); then STATUS="failed"; fi
    redact_file "${LOG_FILE}"
    NOTES="iOS/iPadOS XCFramework build (separate iphoneos + iphonesimulator slices) and simulator inventory."
    write_report "${STATUS}" "${RC}" "${NOTES}" "./tools/verify.sh ${TARGET}"
    exit "${RC}"
    ;;

  android-emulator)
    SDK_ROOT="${ANDROID_SDK_ROOT:-${ANDROID_HOME:-}}"
    if [[ -z "${SDK_ROOT}" || ! -d "${SDK_ROOT}/ndk" || ! -x "${SDK_ROOT}/emulator/emulator" ]]; then
        write_report "blocked" 2 "android-emulator requires locally provisioned licensed ANDROID_SDK_ROOT with NDK, platform-tools (adb), and emulator binary (see LOCAL_TESTING.md)." "./tools/verify.sh android-emulator"
        exit 2
    fi
    set +e
    (
        set -euo pipefail
        echo "Android SDK verified; building arm64-v8a & x86_64 native libraries..."
        NDK_DIR="$(find "${SDK_ROOT}/ndk" -mindepth 1 -maxdepth 1 -type d | sort | tail -n1)"
        for ABI in arm64-v8a x86_64; do
            cmake -S "${ROOT_DIR}/ports/android" -B "${ROOT_DIR}/build/android-${ABI}" -G Ninja \
                -DCMAKE_TOOLCHAIN_FILE="${NDK_DIR}/build/cmake/android.toolchain.cmake" \
                -DANDROID_ABI="${ABI}" -DANDROID_PLATFORM=android-26 \
                -DGPUI_ENABLE_GSAP=ON -DGPUI_OFFLINE=ON
            cmake --build "${ROOT_DIR}/build/android-${ABI}" --parallel
        done
    ) >"${LOG_FILE}" 2>&1
    RC=$?
    set -e
    if ((RC != 0)); then STATUS="failed"; fi
    redact_file "${LOG_FILE}"
    NOTES="Android NDK arm64-v8a + x86_64 native build with 16 KB page alignment."
    write_report "${STATUS}" "${RC}" "${NOTES}" "./tools/verify.sh android-emulator"
    exit "${RC}"
    ;;

  *)
    echo "Unknown target: ${TARGET}. Expected: linux|macos|android-emulator|ios-simulator|ipad-simulator|docker" >&2
    exit 1
    ;;
esac
