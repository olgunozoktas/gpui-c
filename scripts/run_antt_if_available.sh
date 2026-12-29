#!/usr/bin/env bash
# Runs AnTT Polyglot v2.0.0 formal verification on GPUI-C verified C kernels
# and emits SARIF 2.1.0 output under reports/antt/.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ANTT_BIN="${ANTT_BIN:-}"
if [ -z "$ANTT_BIN" ]; then
    if command -v antt >/dev/null 2>&1; then
        ANTT_BIN="$(command -v antt)"
    elif command -v antt-polyglot >/dev/null 2>&1; then
        ANTT_BIN="$(command -v antt-polyglot)"
    fi
fi

if [ -z "$ANTT_BIN" ] || [ ! -x "$ANTT_BIN" ]; then
    echo "SKIPPED: antt binary not found on PATH or ANTT_BIN."
    exit 0
fi

cd "$ROOT_DIR"
mkdir -p reports/antt
report=$(mktemp reports/antt/gpui_verified.XXXXXX)
trap 'rm -f "$report"' EXIT
echo "Running AnTT Polyglot on GPUI-C core kernels..."
"$ANTT_BIN" verify --lang c --only-antt --min-obligations 12 --sarif src/core/gpui_verified.c > "$report"
mv "$report" reports/antt/gpui_verified.sarif
