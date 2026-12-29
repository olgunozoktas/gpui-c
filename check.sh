#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -f "$tmp/map" "$tmp/ui" "$tmp/cpp"; rmdir "$tmp"' EXIT
flags="-Wall -Wextra -Wpedantic -Wconversion -Werror -O2"
${CC:-cc} -std=c99 $flags ${CFLAGS:-} test.c -o "$tmp/map"
${CC:-cc} -std=c99 $flags ${CFLAGS:-} test_ui.c -o "$tmp/ui"
${CXX:-c++} -x c++ -std=c++11 $flags test.c -o "$tmp/cpp"
"$tmp/map"
"$tmp/ui"
"$tmp/cpp"
