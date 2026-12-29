#!/usr/bin/env bash
# Usage: scripts/test_gsap_coexist.sh build/release-gsap [compiler/linker flags...]
set -euo pipefail
lib="${1:?compact native build directory}/libgpui_c.a"
shift
root=$(cd "$(dirname "$0")/.." && pwd)
src="$root/deps/src/gsap-c"
GPUI_REQUIRE_EXTRACTED=1 GPUI_MANIFEST="$root/deps/manifest.json" "$root/scripts/verify_deps.sh"

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
# Check references too. An unresolved stock reference can silently bind to
# the application's engine even when no public GSAP definition leaks.
nm -g -P "$lib" > "$tmp/symbols"
if grep -E '^_?gsap_' "$tmp/symbols"; then
    echo "Unprefixed GSAP symbols in $lib" >&2
    exit 1
fi
grep -Eq '^_?gpui_private_gsap_engine_init T ' "$tmp/symbols"

cc=${CC:-gcc}
for unit in verified math ease extended plugins morphsvg scrolltrigger core; do
    "$cc" -std=c11 -O2 "$@" -I"$src/include" -c "$src/src/gsap_$unit.c" -o "$tmp/$unit.o"
done
ar rcs "$tmp/stock.a" "$tmp"/*.o

# Run the binding generation, reset and teardown checks with a live stock
# engine. Keep the consumer translation units on their own public headers.
"$cc" -std=c23 -O2 "$@" -I"$root/include" -Dmain=gpui_boundary \
    -c "$root/benchmarks/gsap_boundary.c" -o "$tmp/adapter.o"
"$cc" -std=c11 -O2 "$@" -UNDEBUG -I"$src/include" -x c -c -o "$tmp/app.o" - <<'C'
#include "gsap.h"
#include <assert.h>
#include <stdlib.h>

int gpui_boundary(void);

int main(void) {
    size_t bytes = gsap_engine_required_bytes(1, 4, 2, 16);
    assert(bytes >= sizeof(gsap_engine_t));
    void *arena = malloc(bytes);
    assert(arena);
    gsap_engine_t *stock = gsap_engine_init(arena, bytes, 1, 4, 2, 16);
    assert(stock);
    const double cubic[] = {0, 0, .25, .25, .75, .75, 1, 1};
    assert(gsap_ease_register_cubic(&stock->eases, cubic, 1) == GSAP_EASE_CUSTOM_BASE);
    assert(gpui_boundary() == 0);
    /* The private registry only has room for one ease. */
    assert(gsap_ease_register_cubic(&stock->eases, cubic, 1) == GSAP_EASE_CUSTOM_BASE + 1);
    gsap_engine_reset(stock);
    assert(stock->eases.custom_count == 0);
    free(arena);
    return 0;
}
C

for order in gpui-first stock-first; do
    libs=("$lib" "$tmp/stock.a")
    if [[ $order == stock-first ]]; then libs=("$tmp/stock.a" "$lib"); fi
    "$cc" "$@" "$tmp/app.o" "$tmp/adapter.o" "${libs[@]}" -lm -o "$tmp/$order"
    "$tmp/$order"
    echo "GSAP coexistence PASS ($order)"
done
