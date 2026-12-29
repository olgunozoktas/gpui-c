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

mkdir -p "$ROOT_DIR/reports/antt"
echo "Running AnTT Polyglot ($ANTT_BIN) on src/core/gpui_verified.c ..."
"$ANTT_BIN" verify "$ROOT_DIR/src/core/gpui_verified.c" --lang c --sarif "$ROOT_DIR/reports/antt/gpui_verified.sarif"
