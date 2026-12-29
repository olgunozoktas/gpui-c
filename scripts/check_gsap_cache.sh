#!/usr/bin/env bash
# Test the native boundary before running the cache trial.
set -euo pipefail
for v in old new cache; do
    d=${1:?output directory from build_gsap_pair.sh}/$v
    lib="$d/build/release-gsap/libgpui_c.a"
    gcc -std=c23 -Wall -Wextra -Werror -O2 -I"$d/include" benchmarks/gsap_boundary.c \
        "$lib" -lm -o "$d/boundary"
    "$d/boundary"
    gcc -std=c11 -O2 -I"$d/deps/src/gsap-c/include" benchmarks/gsap_sizes.c \
        "$lib" -lm -o "$d/sizes"
    "$d/sizes" > "$d/sizes.json"
done
