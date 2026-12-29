#!/usr/bin/env bash
# Negative supply-chain fixture tests for GPUI-C.
# Proves every integrity check actually fails on corrupted, missing, wrong-hash,
# or stale inputs before compilation, and succeeds cleanly in offline mode.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TMP_DIR="$(mktemp -d /tmp/gpui_sc_test.XXXXXX)"
trap 'rm -rf "$TMP_DIR"' EXIT

chmod +x "$ROOT_DIR/scripts/prepare_deps.sh" "$ROOT_DIR/scripts/verify_deps.sh"

# 1. Positive baseline (offline prepare + verify)
echo "[TEST 1] Offline prepare + verify with valid archive..."
GPUI_OFFLINE=1 "$ROOT_DIR/scripts/prepare_deps.sh"
"$ROOT_DIR/scripts/verify_deps.sh"

# Helper: stage isolated copy of deps/
stage_copy() {
    local dst="$1"
    mkdir -p "$dst/deps/cache" "$dst/deps/patches" "$dst/scripts"
    cp "$ROOT_DIR/deps/manifest.json" "$dst/deps/manifest.json"
    cp "$ROOT_DIR/deps/cache/"*.tar.gz "$dst/deps/cache/"
    cp "$ROOT_DIR/scripts/prepare_deps.sh" "$ROOT_DIR/scripts/verify_deps.sh" "$ROOT_DIR/scripts/verify_tree.py" "$dst/scripts/"
}

# 2. Negative: missing archive in offline mode MUST fail
echo "[TEST 2] Missing archive in offline mode..."
T2="$TMP_DIR/t2"
stage_copy "$T2"
rm -f "$T2/deps/cache/"*.tar.gz
if GPUI_OFFLINE=1 "$T2/scripts/prepare_deps.sh" >/dev/null 2>&1; then
    echo "FAIL: missing archive should have failed!" >&2
    exit 1
fi
echo "  -> Rejected as expected."

# 3. Negative: 1-byte corrupted archive MUST fail SHA-256 check before extraction
echo "[TEST 3] Corrupted archive byte..."
T3="$TMP_DIR/t3"
stage_copy "$T3"
ARCH=$(ls "$T3/deps/cache/"*.tar.gz)
printf '\x00' >> "$ARCH"
if GPUI_OFFLINE=1 "$T3/scripts/prepare_deps.sh" >/dev/null 2>&1; then
    echo "FAIL: corrupted archive should have failed!" >&2
    exit 1
fi
if [ -d "$T3/deps/src/gsap-c" ]; then
    echo "FAIL: corrupted archive must not be extracted!" >&2
    exit 1
fi
echo "  -> Rejected before extraction as expected."

# 4. Negative: wrong manifest hash MUST fail verify_deps
echo "[TEST 4] Wrong manifest SHA-256..."
T4="$TMP_DIR/t4"
stage_copy "$T4"
python3 - "$T4/deps/manifest.json" <<'PY'
import json, sys
p = sys.argv[1]
d = json.load(open(p))
d["dependencies"][0]["sha256"] = "0" * 64
json.dump(d, open(p, "w"), indent=2)
PY
if GPUI_REQUIRE_EXTRACTED=0 "$T4/scripts/verify_deps.sh" >/dev/null 2>&1; then
    echo "FAIL: mismatched manifest sha256 should have failed!" >&2
    exit 1
fi
echo "  -> Rejected as expected."

# 5. Negative: floating branch/tag revision MUST fail verify_deps
echo "[TEST 5] Non-pinned floating revision..."
T5="$TMP_DIR/t5"
stage_copy "$T5"
python3 - "$T5/deps/manifest.json" <<'PY'
import json, sys
p = sys.argv[1]
d = json.load(open(p))
d["dependencies"][0]["revision"] = "main"
json.dump(d, open(p, "w"), indent=2)
PY
if GPUI_REQUIRE_EXTRACTED=0 "$T5/scripts/verify_deps.sh" >/dev/null 2>&1; then
    echo "FAIL: floating revision 'main' should have failed!" >&2
    exit 1
fi
echo "  -> Rejected as expected."

# 6. Negative: stale extracted stamp MUST fail verify_deps
echo "[TEST 6] Stale extracted tree stamp..."
T6="$TMP_DIR/t6"
stage_copy "$T6"
GPUI_OFFLINE=1 "$T6/scripts/prepare_deps.sh" >/dev/null
python3 - "$T6/deps/src/gsap-c/.gpui_verified_stamp.json" <<'PY'
import json, sys
p = sys.argv[1]
d = json.load(open(p))
d["revision"] = "1" * 40
json.dump(d, open(p, "w"), indent=2)
PY
if "$T6/scripts/verify_deps.sh" >/dev/null 2>&1; then
    echo "FAIL: stale extracted stamp should have failed!" >&2
    exit 1
fi
echo "  -> Rejected as expected."

# 7. Negative: tar path-traversal (../escape.txt) inside matching-SHA-256 archive MUST fail
echo "[TEST 7] Tar path-traversal entry inside valid-SHA-256 archive..."
T7="$TMP_DIR/t7"
stage_copy "$T7"
python3 - "$T7" <<'PY'
import hashlib, io, json, os, tarfile, sys
root = sys.argv[1]
m_path = os.path.join(root, "deps", "manifest.json")
m = json.load(open(m_path))
dep = m["dependencies"][0]
arch = os.path.join(root, dep["archive"])
with tarfile.open(arch, "w:gz") as tf:
    ti = tarfile.TarInfo(name=dep["strip_prefix"] + "/../../escape.txt")
    payload = b"pwned"
    ti.size = len(payload)
    tf.addfile(ti, io.BytesIO(payload))
dep["sha256"] = hashlib.sha256(open(arch, "rb").read()).hexdigest()
json.dump(m, open(m_path, "w"), indent=2)
PY
if GPUI_OFFLINE=1 "$T7/scripts/prepare_deps.sh" >/dev/null 2>&1; then
    echo "FAIL: tar path-traversal should have been rejected!" >&2
    exit 1
fi
if [ -f "$T7/deps/escape.txt" ]; then
    echo "FAIL: path traversal wrote outside extract_dir!" >&2
    exit 1
fi
echo "  -> Rejected as expected."

# 8. Negative: tar symlink entry inside matching-SHA-256 archive MUST fail
echo "[TEST 8] Tar symlink entry inside valid-SHA-256 archive..."
T8="$TMP_DIR/t8"
stage_copy "$T8"
python3 - "$T8" <<'PY'
import hashlib, json, os, tarfile, sys
root = sys.argv[1]
m_path = os.path.join(root, "deps", "manifest.json")
m = json.load(open(m_path))
dep = m["dependencies"][0]
arch = os.path.join(root, dep["archive"])
with tarfile.open(arch, "w:gz") as tf:
    ti = tarfile.TarInfo(name=dep["strip_prefix"] + "/evil_link")
    ti.type = tarfile.SYMTYPE
    ti.linkname = "/etc/passwd"
    tf.addfile(ti)
dep["sha256"] = hashlib.sha256(open(arch, "rb").read()).hexdigest()
json.dump(m, open(m_path, "w"), indent=2)
PY
if GPUI_OFFLINE=1 "$T8/scripts/prepare_deps.sh" >/dev/null 2>&1; then
    echo "FAIL: tar symlink entry should have been rejected!" >&2
    exit 1
fi
echo "  -> Rejected as expected."

echo "[TEST 9] Local source drift with original metadata..."
T9="$TMP_DIR/t9"
stage_copy "$T9"
"$T9/scripts/prepare_deps.sh"
printf '\n' >> "$T9/deps/src/gsap-c/src/gsap_math.c"
for tool in prepare_deps verify_deps; do
    if "$T9/scripts/$tool.sh" >"$T9/log" 2>&1; then
        echo "FAIL: modified dependency accepted by $tool" >&2
        exit 1
    fi
    grep -q 'source mismatch\|unexpected file metadata' "$T9/log"
done
echo "ALL 9 SUPPLY-CHAIN TESTS PASSED."
