#!/usr/bin/env bash
# Explicit offline-capable dependency preparation for GPUI-C.
# Verifies every archive against deps/manifest.json SHA-256 BEFORE extraction.
# Never downloads silently when GPUI_OFFLINE=1. Zero Node.js dependency.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
MANIFEST="${GPUI_MANIFEST:-$ROOT_DIR/deps/manifest.json}"
OFFLINE="${GPUI_OFFLINE:-1}"
ONLY_DEP="${1:-all}"

python3 - "$ROOT_DIR" "$MANIFEST" "$OFFLINE" "$ONLY_DEP" <<'PY'
import subprocess
import hashlib
import json
import os
import shutil
import sys
import tarfile
import urllib.request

root, manifest_path, offline_str, only_dep = sys.argv[1:5]
offline = offline_str not in ("0", "false", "FALSE", "no")

if not os.path.isfile(manifest_path):
    sys.stderr.write(f"ERROR: manifest not found: {manifest_path}\n")
    sys.exit(2)

with open(manifest_path, "r", encoding="utf-8") as f:
    manifest = json.load(f)

def sha256_file(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as fp:
        for chunk in iter(lambda: fp.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()

for dep in manifest.get("dependencies", []):
    name = dep["name"]
    if only_dep != "all" and only_dep != name:
        continue
    archive_path = os.path.join(root, dep["archive"])
    extract_dir = os.path.join(root, dep["extract_dir"])
    expected_sha = dep["sha256"].lower()
    strip_prefix = dep["strip_prefix"].rstrip("/") + "/"

    rev = dep["revision"]
    if len(rev) != 40 or any(c not in "0123456789abcdef" for c in rev.lower()):
        sys.stderr.write(f"ERROR: dependency {name} revision is not a 40-char commit hash: {rev}\n")
        sys.exit(3)

    if not os.path.isfile(archive_path):
        if offline:
            sys.stderr.write(f"ERROR: offline mode active and archive missing: {archive_path}\n")
            sys.exit(3)
        os.makedirs(os.path.dirname(archive_path), exist_ok=True)
        url = dep["source_url"]
        if not url.startswith("https://"):
            sys.stderr.write(f"ERROR: refusing non-HTTPS source URL: {url}\n")
            sys.exit(3)
        tmp_path = archive_path + ".tmp"
        print(f"Downloading {name} from {url} ...")
        urllib.request.urlretrieve(url, tmp_path)
        actual = sha256_file(tmp_path)
        if actual != expected_sha:
            os.remove(tmp_path)
            sys.stderr.write(
                f"ERROR: SHA-256 mismatch for downloaded {name}: expected {expected_sha}, got {actual}\n"
            )
            sys.exit(4)
        os.replace(tmp_path, archive_path)

    actual_sha = sha256_file(archive_path)
    if actual_sha != expected_sha:
        sys.stderr.write(
            f"ERROR: SHA-256 mismatch for {archive_path}: expected {expected_sha}, got {actual_sha}\n"
        )
        sys.exit(4)

    # Validate patches list
    for patch in dep.get("patches", []):
        p_path = os.path.join(root, patch["file"])
        if not os.path.isfile(p_path):
            sys.stderr.write(f"ERROR: missing patch file: {p_path}\n")
            sys.exit(5)
        if sha256_file(p_path) != patch["sha256"].lower():
            sys.stderr.write(f"ERROR: patch digest mismatch: {p_path}\n")
            sys.exit(5)

    # Check stamp to avoid unnecessary re-extraction while guaranteeing freshness
    stamp_path = os.path.join(extract_dir, ".gpui_verified_stamp.json")
    want_stamp = {
        "name": name,
        "revision": dep["revision"],
        "sha256": expected_sha,
        "patches": dep.get("patches", []),
    }
    if os.path.isfile(stamp_path):
        try:
            with open(stamp_path, "r", encoding="utf-8") as sf:
                have = json.load(sf)
            if have == want_stamp:
                subprocess.run([sys.executable, "-I", os.path.join(root, "scripts/verify_tree.py"),
                    archive_path, extract_dir, dep["strip_prefix"], dep["sha256"].lower()], check=True)
                print(f"[prepare_deps] OK (cached & verified): {name} @ {dep['revision'][:12]} ({expected_sha[:12]})")
                continue
        except (OSError, ValueError):
            pass

    if os.path.isdir(extract_dir):
        shutil.rmtree(extract_dir)
    os.makedirs(extract_dir, exist_ok=True)
    real_extract = os.path.realpath(extract_dir)

    with tarfile.open(archive_path, "r:gz") as tf:
        for member in tf.getmembers():
            if member.issym() or member.islnk() or member.isdev():
                sys.stderr.write(f"ERROR: refusing symlink/hardlink/device tar entry: {member.name}\n")
                sys.exit(6)
            mname = member.name.replace("\\", "/")
            if mname.startswith("/") or ".." in mname.split("/"):
                sys.stderr.write(f"ERROR: unsafe tar path in {archive_path}: {member.name}\n")
                sys.exit(6)
            if mname.rstrip("/") == strip_prefix.rstrip("/"):
                continue
            if not mname.startswith(strip_prefix):
                continue
            rel = mname[len(strip_prefix):]
            if not rel or rel.startswith("/") or ".." in rel.split("/"):
                sys.stderr.write(f"ERROR: unsafe tar path in {archive_path}: {member.name}\n")
                sys.exit(6)
            dst = os.path.join(extract_dir, rel)
            real_dst = os.path.realpath(os.path.dirname(dst))
            if not (real_dst == real_extract or real_dst.startswith(real_extract + os.sep)):
                sys.stderr.write(f"ERROR: tar entry escapes extract_dir: {member.name}\n")
                sys.exit(6)
            if member.isdir():
                os.makedirs(dst, exist_ok=True)
            elif member.isfile():
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                src_f = tf.extractfile(member)
                assert src_f is not None
                with open(dst, "wb") as out_f:
                    shutil.copyfileobj(src_f, out_f)

    # Verify required source files exist after extraction
    for rel_src in dep.get("sources", []):
        src_full = os.path.join(extract_dir, rel_src)
        if not os.path.isfile(src_full):
            sys.stderr.write(f"ERROR: expected source missing after extraction: {src_full}\n")
            sys.exit(7)

    subprocess.run([sys.executable, "-I", os.path.join(root, "scripts/verify_tree.py"),
                    archive_path, extract_dir, dep["strip_prefix"], dep["sha256"].lower()], check=True)
    with open(stamp_path, "w", encoding="utf-8") as sf:
        json.dump(want_stamp, sf, indent=2, sort_keys=True)
    print(f"[prepare_deps] EXTRACTED & VERIFIED: {name} @ {dep['revision'][:12]} ({expected_sha[:12]})")
PY
