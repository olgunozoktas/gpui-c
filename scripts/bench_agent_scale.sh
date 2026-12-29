#!/usr/bin/env bash
# Usage: scripts/bench_agent_scale.sh [release-build-directory] [full|patch|middle|truncate] or [range|rebuild] [front|middle|near|tail]
# Uses an existing release library. No CMake configure or build runs here.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
build=$(cd "${1:-$root/build/release}" && pwd)
cd "$build"

# Reuse the native benchmark's exact static link dependencies on Ninja builds.
# The shared library also works with other generators.
libs=()
if [[ -f libgpui_c.a && -f build.ninja ]]; then
    flags=$(awk '/^build bench_agent: / {target=1} target && /^  LINK_LIBRARIES = / {
        sub(/^  LINK_LIBRARIES = /, ""); print; exit
    }' build.ninja)
    if [[ $flags == *libgpui_c.a* ]]; then
        read -r -a libs <<< "$flags"
    fi
fi
if (( ${#libs[@]} == 0 )); then
    if [[ ! -f libgpui_c.so && ! -f libgpui_c.dylib ]]; then
        echo "Build the native release library with benchmarks or shared libraries enabled first." >&2
        exit 1
    fi
    libs=(-L. "-Wl,-rpath,$build" -lgpui_c)
fi

"${CC:-cc}" -std=c23 -O3 -DNDEBUG -I"$root/include" "$root/benchmarks/bench_agent_scale.c" \
    "${libs[@]}" -o bench_agent_scale
./bench_agent_scale "${@:2}"
