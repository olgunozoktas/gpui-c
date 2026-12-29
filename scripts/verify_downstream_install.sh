#!/usr/bin/env bash
# Verifies standalone downstream C23 consumer integration using ONLY installed
# public headers (<gpui/gpui.h>, <gpui/gsap.h>) and pkg-config — zero private headers, zero Node.js.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TMP_DIR="$(mktemp -d /tmp/gpui_downstream.XXXXXX)"
trap 'rm -rf "$TMP_DIR"' EXIT

cmake --install "$ROOT_DIR/build/release-gsap" --prefix "$TMP_DIR/prefix" >/dev/null

cat > "$TMP_DIR/consumer.c" <<'C'
#include <gpui/gpui.h>
#include <gpui/gsap.h>
#include <stdio.h>
#include <math.h>

int main(void) {
    gpui_allocator_t alloc = gpui_allocator_system();
    gpui_gsap_config_t cfg = gpui_gsap_config_default();
    gpui_gsap_t *g = gpui_gsap_create(&cfg, alloc);
    if (g == nullptr) { return 1; }
    gpui_gsap_binding_t b = GPUI_GSAP_BINDING_INVALID;
    if (gpui_gsap_bind(g, 1ULL, &b) != GPUI_OK) { return 2; }
    gpui_gsap_prop_target_t pt = {.prop = GPUI_GSAP_PROP_X, .to_value = 120.0};
    gpui_gsap_tween_opts_t o = gpui_gsap_tween_opts_default(0.2);
    if (gpui_gsap_to(g, b, &pt, 1U, &o, nullptr) != GPUI_OK) { return 3; }
    bool changed = false;
    gpui_gsap_sched_hint_t hint = GPUI_GSAP_SCHED_IDLE;
    if (gpui_gsap_step(g, 0.25, 1ULL, &changed, &hint) != GPUI_OK) { return 4; }
    double x = 0.0;
    if (gpui_gsap_get(g, b, GPUI_GSAP_PROP_X, &x) != GPUI_OK || fabs(x - 120.0) > 1e-6) { return 5; }
    gpui_gsap_destroy(g);
    printf("[downstream_consumer] PASS: installed public headers + pkg-config linked & ran cleanly (x=%.1f)\n", x);
    return 0;
}
C

PKG_CONFIG_PATH="$TMP_DIR/prefix/lib/pkgconfig" \
gcc -std=c2x -O2 -Wall -Wextra -Werror "$TMP_DIR/consumer.c" \
    $(PKG_CONFIG_PATH="$TMP_DIR/prefix/lib/pkgconfig" pkg-config --cflags --libs gpui-c) \
    -o "$TMP_DIR/consumer"

LD_LIBRARY_PATH="$TMP_DIR/prefix/lib:${LD_LIBRARY_PATH:-}" "$TMP_DIR/consumer"

# Also verify GSAP=OFF install excludes gsap.h and GPUI_HAS_GSAP
cmake --install "$ROOT_DIR/build/release" --prefix "$TMP_DIR/prefix_nogsap" >/dev/null
if [[ -f "$TMP_DIR/prefix_nogsap/include/gpui/gsap.h" ]]; then
    echo "FAIL: gsap.h leaked into GSAP=OFF install prefix" >&2
    exit 1
fi
nogsap_flags=$(PKG_CONFIG_LIBDIR="$TMP_DIR/prefix_nogsap/lib/pkgconfig" PKG_CONFIG_PATH= pkg-config --cflags gpui-c)
if [[ "$nogsap_flags" == *GPUI_HAS_GSAP* ]]; then
    echo "FAIL: GPUI_HAS_GSAP leaked into GSAP=OFF gpui-c.pc" >&2
    exit 1
fi
echo "[downstream_consumer] PASS: GSAP=OFF install cleanly excludes gsap.h and GPUI_HAS_GSAP"
