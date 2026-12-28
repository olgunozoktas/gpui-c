#!/usr/bin/env bash
set -euo pipefail

if command -v antt-polyglot >/dev/null 2>&1; then
    echo "Running antt-polyglot verification..."
    antt-polyglot verify .
elif command -v antt >/dev/null 2>&1; then
    echo "Running antt verification..."
    antt verify .
else
    echo "SKIPPED: antt-polyglot is not installed or repository olgunozoktas/antt-polyglot is not accessible in this environment (HTTP 403)."
    echo "See ANTT_RESULTS.md for details. Do NOT report AnTT as passed."
    exit 0
fi
