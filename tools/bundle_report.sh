#!/usr/bin/env bash
# Validates a local verification report directory under artifacts/<rev>/<target>/<arch>/<run-id>/
# checks redaction & SHA256SUMS, and bundles it into a portable .tar.gz archive (never uploads).
set -euo pipefail

if [[ $# -ne 1 ]]; then
    echo "Usage: $0 <path-to-artifacts-run-dir>" >&2
    exit 1
fi

RUN_DIR="$(cd "$1" && pwd)"
test -f "${RUN_DIR}/result.json" || { echo "FAIL: missing result.json in ${RUN_DIR}" >&2; exit 1; }
test -f "${RUN_DIR}/SHA256SUMS" || { echo "FAIL: missing SHA256SUMS in ${RUN_DIR}" >&2; exit 1; }

(cd "${RUN_DIR}" && sha256sum -c SHA256SUMS)

# Redaction sanity check: ensure no raw /home/<user> or /Users/<user> leaked into result.json or summary.md
if grep -E '(/home/[a-zA-Z0-9._-]+|/Users/[a-zA-Z0-9._-]+|ghp_[a-zA-Z0-9]+|AKIA[0-9A-Z]{16})' "${RUN_DIR}/result.json" "${RUN_DIR}/summary.md" 2>/dev/null; then
    echo "FAIL: unredacted personal path or secret detected in report!" >&2
    exit 1
fi

OUT_TAR="${RUN_DIR}.tar.gz"
tar -C "$(dirname "${RUN_DIR}")" -czf "${OUT_TAR}" "$(basename "${RUN_DIR}")"
echo "[bundle_report] PASS: validated & bundled ${OUT_TAR} (local only; never uploaded automatically)"
