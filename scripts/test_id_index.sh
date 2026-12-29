#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
out=$(mktemp -d)
trap 'rm -f "$out/id_index.h" "$out/id_index.c" "$out/check-c" "$out/check-cpp"; rmdir "$out"' EXIT
cp "$root/include/gpui/id_index.h" "$root/examples/id_index.c" "$out/"
flags=(-Wall -Wextra -Werror -pedantic -O2)
"${CC:-cc}" -std=c99 "${flags[@]}" "$out/id_index.c" -o "$out/check-c"
"${CXX:-c++}" -x c++ -std=c++11 "${flags[@]}" "$out/id_index.c" -o "$out/check-cpp"
"$out/check-c"
"$out/check-cpp"
