#!/usr/bin/env bash
# Strict supply-chain verifier for GPUI-C.
# Checks manifest integrity, archive SHA-256, extracted stamp, patch digests,
# and verifies no unexpected floating/unpinned inputs exist.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
MANIFEST="${GPUI_MANIFEST:-$ROOT_DIR/deps/manifest.json}"
REQUIRE_EXTRACTED="${GPUI_REQUIRE_EXTRACTED:-1}"

python3 - "$ROOT_DIR" "$MANIFEST" "$REQUIRE_EXTRACTED" <<'PY'
import subprocess
import hashlib
import json
import os
import sys

root, manifest_path, req_ext = sys.argv[1:4]
require_extracted = req_ext not in ("0", "false", "FALSE", "no")

if not os.path.isfile(manifest_path):
    sys.stderr.write(f"VERIFY_FAIL: manifest missing: {manifest_path}\n")
    sys.exit(2)

with open(manifest_path, "r", encoding="utf-8") as f:
    manifest = json.load(f)

def sha256_file(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as fp:
        for chunk in iter(lambda: fp.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()

if manifest.get("toolchain", {}).get("node_required") is not False:
    sys.stderr.write("VERIFY_FAIL: manifest must declare node_required=false\n")
    sys.exit(2)

for dep in manifest.get("dependencies", []):
    name = dep["name"]
    rev = dep["revision"]
    if len(rev) != 40 or any(c not in "0123456789abcdef" for c in rev.lower()):
        sys.stderr.write(f"VERIFY_FAIL: dependency {name} revision is not a pinned 40-char commit hash: {rev}\n")
        sys.exit(3)

    archive_path = os.path.join(root, dep["archive"])
    if not os.path.isfile(archive_path):
        sys.stderr.write(f"VERIFY_FAIL: archive missing for {name}: {archive_path}\n")
        sys.exit(4)

    expected = dep["sha256"].lower()
    actual = sha256_file(archive_path)
    if actual != expected:
        sys.stderr.write(f"VERIFY_FAIL: archive digest mismatch for {name}: expected {expected}, got {actual}\n")
        sys.exit(5)

    for patch in dep.get("patches", []):
        p_path = os.path.join(root, patch["file"])
        if not os.path.isfile(p_path):
            sys.stderr.write(f"VERIFY_FAIL: patch missing: {p_path}\n")
            sys.exit(6)
        if sha256_file(p_path) != patch["sha256"].lower():
            sys.stderr.write(f"VERIFY_FAIL: patch digest mismatch: {p_path}\n")
            sys.exit(6)

    if require_extracted:
        extract_dir = os.path.join(root, dep["extract_dir"])
        stamp_path = os.path.join(extract_dir, ".gpui_verified_stamp.json")
        if not os.path.isfile(stamp_path):
            sys.stderr.write(f"VERIFY_FAIL: extracted stamp missing for {name}: {stamp_path}\n")
            sys.exit(7)
        with open(stamp_path, "r", encoding="utf-8") as sf:
            stamp = json.load(sf)
        if stamp.get("sha256") != expected or stamp.get("revision") != rev or stamp.get("patches") != dep.get("patches", []):
            sys.stderr.write(f"VERIFY_FAIL: stale or mismatched extracted tree for {name}\n")
            sys.exit(8)
        subprocess.run([sys.executable, "-I", os.path.join(root, "scripts/verify_tree.py"),
                    archive_path, extract_dir, dep["strip_prefix"], dep["sha256"].lower()], check=True)
        for rel_src in dep.get("sources", []):
            if not os.path.isfile(os.path.join(extract_dir, rel_src)):
                sys.stderr.write(f"VERIFY_FAIL: missing source {rel_src} in {extract_dir}\n")
                sys.exit(9)

    print(f"[verify_deps] PASS: {name} rev={rev[:12]} sha256={actual[:16]}... license={dep['license']}")
PY
