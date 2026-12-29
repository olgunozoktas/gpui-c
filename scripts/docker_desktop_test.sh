#!/usr/bin/env bash
set -euo pipefail

echo "[desktop-test] arch=$(uname -m) user=$(id -un) ($(id -u))"
GPUI_OFFLINE=1 ./scripts/prepare_deps.sh
./scripts/verify_deps.sh
cmake --preset release-gsap
cmake --build --preset release-gsap --target gui_smoke_runner --parallel

echo "=== [desktop-test] X11 under Xvfb ==="
xvfb-run -a -s "-screen 0 1024x768x24" \
    ./build/release-gsap/gui_smoke_runner --platform x11 --screenshot /tmp/x11_smoke.ppm

echo "=== [desktop-test] Native Wayland under Headless Weston (NO DISPLAY / NO XWayland) ==="
WL_RT=/tmp/gpui_wl_rt
rm -rf "$WL_RT"
mkdir -p "$WL_RT"
chmod 700 "$WL_RT"

WPID=""
cleanup() {
    if [ -n "$WPID" ]; then
        kill "$WPID" 2>/dev/null || true
        wait "$WPID" 2>/dev/null || true
    fi
}
trap cleanup EXIT

env -u DISPLAY XDG_RUNTIME_DIR="$WL_RT" \
    weston --backend=headless --socket=gpui-wl-0 --width=1024 --height=768 --no-config \
    >/tmp/weston.log 2>&1 &
WPID=$!

for _ in $(seq 1 50); do
    if [ -S "$WL_RT/gpui-wl-0" ]; then
        break
    fi
    sleep 0.1
done

if [ ! -S "$WL_RT/gpui-wl-0" ]; then
    echo "[desktop-test] ERROR: Weston Wayland socket did not appear" >&2
    cat /tmp/weston.log >&2 || true
    exit 1
fi

env -u DISPLAY XDG_RUNTIME_DIR="$WL_RT" WAYLAND_DISPLAY=gpui-wl-0 \
    ./build/release-gsap/gui_smoke_runner --platform wayland --screenshot /tmp/wl_smoke.ppm

X11_HASH=$(sha256sum /tmp/x11_smoke.ppm | awk '{print $1}')
WL_HASH=$(sha256sum /tmp/wl_smoke.ppm | awk '{print $1}')
echo "[desktop-test] X11 PPM SHA-256:     $X11_HASH"
echo "[desktop-test] Wayland PPM SHA-256: $WL_HASH"
if [ "$X11_HASH" != "$WL_HASH" ]; then
    echo "[desktop-test] ERROR: X11 and Wayland framebuffer screenshots differ!" >&2
    exit 1
fi
echo "[desktop-test] PASS (X11 + Native Wayland bit-for-bit identical)"
