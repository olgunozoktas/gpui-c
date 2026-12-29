#!/usr/bin/env python3
"""
GPUI-C Web Package & Verification Tool (Node-free, stdlib-only).
Combines matching scalar + SIMD128 WASM builds of the same revision & GSAP config,
cleans out_dir before staging, verifies binary invariants via inspect_wasm.py,
emits per-distribution SBOM & provenance without clobbering sibling configs,
and supports read-only verification with explicit --expect-gsap enforcement.
"""
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile


def sha256_file(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as fp:
        for chunk in iter(lambda: fp.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def git_rev_with_dirty(root: str) -> str:
    try:
        rev = subprocess.check_output(["git", "-C", root, "rev-parse", "HEAD"], text=True).strip()
        dirty = subprocess.check_output(["git", "-C", root, "status", "--porcelain"], text=True).strip()
        return f"{rev}-dirty" if dirty else rev
    except Exception:
        return "unknown"


def run_inspector(root: str, wasm_path: str, expect_simd: str, expect_gsap: str, json_out: str):
    cmd = [
        sys.executable,
        os.path.join(root, "scripts", "inspect_wasm.py"),
        wasm_path,
        "--expect-simd", expect_simd,
        "--expect-gsap", expect_gsap,
        "--json-out", json_out,
    ]
    subprocess.check_call(cmd)
    with open(json_out, "r", encoding="utf-8") as f:
        return json.load(f)


def cmd_package(args):
    root = os.path.abspath(args.root)
    out_dir = os.path.abspath(args.out_dir)

    scalar_src = os.path.abspath(args.scalar_wasm)
    simd_src = os.path.abspath(args.simd_wasm)

    if not os.path.isfile(scalar_src):
        sys.stderr.write(f"PACKAGE_FAIL: missing scalar WASM artifact: {scalar_src}\n")
        sys.exit(2)
    if not os.path.isfile(simd_src):
        sys.stderr.write(f"PACKAGE_FAIL: missing SIMD128 WASM artifact: {simd_src}\n")
        sys.exit(2)

    scalar_meta_p = scalar_src + ".meta.json"
    simd_meta_p = simd_src + ".meta.json"
    if not os.path.isfile(scalar_meta_p) or not os.path.isfile(simd_meta_p):
        sys.stderr.write("PACKAGE_FAIL: missing build metadata (.meta.json) alongside WASM inputs\n")
        sys.exit(3)

    scalar_meta = json.load(open(scalar_meta_p, "r", encoding="utf-8"))
    simd_meta = json.load(open(simd_meta_p, "r", encoding="utf-8"))
    for path, meta in ((scalar_src, scalar_meta), (simd_src, simd_meta)):
        if meta.get("sha256") != sha256_file(path):
            sys.stderr.write(f"PACKAGE_FAIL: stale or missing build digest for {path}\n")
            sys.exit(2)
    if scalar_meta.get("gsap_enabled") != simd_meta.get("gsap_enabled"):
        sys.stderr.write("PACKAGE_FAIL: scalar and SIMD128 builds disagree on GPUI_ENABLE_GSAP!\n")
        sys.exit(4)
    if scalar_meta.get("git_revision") != simd_meta.get("git_revision"):
        sys.stderr.write("PACKAGE_FAIL: scalar and SIMD128 builds are from different revisions!\n")
        sys.exit(4)

    gsap_enabled = bool(scalar_meta.get("gsap_enabled"))
    expect_gsap = "yes" if gsap_enabled else "no"

    # Clean out_dir completely so stale files from previous runs are NEVER swept into manifest.json
    if os.path.isdir(out_dir):
        shutil.rmtree(out_dir)
    os.makedirs(out_dir, exist_ok=True)

    scalar_dst = os.path.join(out_dir, "gpui-c-scalar.wasm")
    simd_dst = os.path.join(out_dir, "gpui-c-simd128.wasm")
    shutil.copyfile(scalar_src, scalar_dst)
    shutil.copyfile(simd_src, simd_dst)

    # Require checked-in ES loader + TS definitions (fail loudly if missing!)
    for fname in ("gpui-c.js", "gpui-c.d.ts"):
        src = os.path.join(root, "wasm", fname)
        if not os.path.isfile(src):
            sys.stderr.write(f"PACKAGE_FAIL: required host runtime file missing: {src}\n")
            sys.exit(2)
        shutil.copyfile(src, os.path.join(out_dir, fname))

    scalar_info = run_inspector(root, scalar_dst, "no", expect_gsap, os.path.join(out_dir, "inspect-scalar.json"))
    simd_info = run_inspector(root, simd_dst, "yes", expect_gsap, os.path.join(out_dir, "inspect-simd128.json"))

    if set(scalar_info["exports"]) != set(simd_info["exports"]):
        sys.stderr.write("PACKAGE_FAIL: scalar and SIMD128 export sets diverge!\n")
        sys.exit(5)

    files = {}
    for fname in sorted(os.listdir(out_dir)):
        fpath = os.path.join(out_dir, fname)
        if os.path.isfile(fpath) and fname not in ("manifest.json", "SHA256SUMS", "sbom.cdx.json", "provenance.json"):
            files[fname] = {
                "bytes": os.path.getsize(fpath),
                "sha256": sha256_file(fpath),
            }

    rev_str = git_rev_with_dirty(root)
    pkg_manifest = {
        "schema_version": 1,
        "project": "gpui-c",
        "version": "0.2.0",
        "git_revision": rev_str,
        "gsap_enabled": gsap_enabled,
        "source_date_epoch": int(os.environ.get("SOURCE_DATE_EPOCH", "1735400000")),
        "node_free": True,
        "wasm_abi_version": 2,
        "imports": scalar_info["imports"],
        "scalar": {
            "file": "gpui-c-scalar.wasm",
            "bytes": scalar_info["bytes"],
            "sha256": scalar_info["sha256"],
            "simd128_opcodes": scalar_info["simd128_opcodes"],
            "gsap_exports": len(scalar_info["gsap_exports"]),
        },
        "simd128": {
            "file": "gpui-c-simd128.wasm",
            "bytes": simd_info["bytes"],
            "sha256": simd_info["sha256"],
            "simd128_opcodes": simd_info["simd128_opcodes"],
            "gsap_exports": len(simd_info["gsap_exports"]),
        },
        "files": files,
        "signing_status": "unsigned (local verification build; no release signing key configured)",
    }

    with open(os.path.join(out_dir, "manifest.json"), "w", encoding="utf-8") as f:
        json.dump(pkg_manifest, f, indent=2, sort_keys=True)

    with open(os.path.join(out_dir, "SHA256SUMS"), "w", encoding="utf-8") as f:
        for fname in sorted(files.keys()):
            f.write(f"{files[fname]['sha256']}  {fname}\n")

    deps_manifest = json.load(open(os.path.join(root, "deps", "manifest.json"), "r", encoding="utf-8"))
    components = []
    if gsap_enabled:
        for d in deps_manifest.get("dependencies", []):
            if d["name"] == "gsap-c":
                components.append({
                    "type": "library",
                    "name": d["name"],
                    "version": d["version"],
                    "licenses": [{"license": {"id": d["license"]}}],
                    "hashes": [{"alg": "SHA-256", "content": d["sha256"]}],
                    "externalReferences": [{"type": "distribution", "url": d["source_url"]}],
                    "properties": [{"name": "git_revision", "value": d["revision"]}],
                })

    sbom = {
        "bomFormat": "CycloneDX",
        "specVersion": "1.5",
        "version": 1,
        "metadata": {
            "component": {
                "type": "framework",
                "name": "gpui-c",
                "version": "0.2.0",
                "licenses": [{"license": {"id": "Apache-2.0"}}],
                "properties": [
                    {"name": "git_revision", "value": rev_str},
                    {"name": "gsap_enabled", "value": str(gsap_enabled).lower()},
                    {"name": "node_free", "value": "true"},
                ],
            }
        },
        "components": components,
    }
    prov = {
        "schema": "gpui-c.provenance.v1",
        "source_revision": rev_str,
        "source_date_epoch": pkg_manifest["source_date_epoch"],
        "gsap_enabled": gsap_enabled,
        "node_free": True,
        "toolchain": deps_manifest.get("toolchain", {}),
        "scalar_meta": scalar_meta,
        "simd128_meta": simd_meta,
        "artifacts": {fname: meta["sha256"] for fname, meta in files.items()},
        "signed": False,
    }

    # Always write per-distribution SBOM & provenance inside out_dir (never clobbered by sibling builds!)
    with open(os.path.join(out_dir, "sbom.cdx.json"), "w", encoding="utf-8") as f:
        json.dump(sbom, f, indent=2, sort_keys=True)
    with open(os.path.join(out_dir, "provenance.json"), "w", encoding="utf-8") as f:
        json.dump(prov, f, indent=2, sort_keys=True)

    # Also write variant-specific reports under reports/ and canonical reports when --canonical-reports is set
    rep_dir = os.path.join(root, "reports")
    os.makedirs(rep_dir, exist_ok=True)
    suffix = "gsap" if gsap_enabled else "nogsap"
    with open(os.path.join(rep_dir, f"sbom-{suffix}.cdx.json"), "w", encoding="utf-8") as f:
        json.dump(sbom, f, indent=2, sort_keys=True)
    with open(os.path.join(rep_dir, f"provenance-{suffix}.json"), "w", encoding="utf-8") as f:
        json.dump(prov, f, indent=2, sort_keys=True)
    if args.canonical_reports:
        with open(os.path.join(rep_dir, "sbom.cdx.json"), "w", encoding="utf-8") as f:
            json.dump(sbom, f, indent=2, sort_keys=True)
        with open(os.path.join(rep_dir, "provenance.json"), "w", encoding="utf-8") as f:
            json.dump(prov, f, indent=2, sort_keys=True)

    print(f"[web_package] Packaged {out_dir} (gsap={gsap_enabled}, scalar={scalar_info['bytes']} B, simd128={simd_info['bytes']} B)")


def cmd_verify(args):
    root = os.path.abspath(args.root)
    out_dir = os.path.abspath(args.out_dir)
    manifest_p = os.path.join(out_dir, "manifest.json")
    if not os.path.isfile(manifest_p):
        sys.stderr.write(f"VERIFY_FAIL: missing {manifest_p}\n")
        sys.exit(2)
    m = json.load(open(manifest_p, "r", encoding="utf-8"))

    if args.expect_gsap == "yes" and not m.get("gsap_enabled"):
        sys.stderr.write("VERIFY_FAIL: expected GSAP-enabled package, got gsap_enabled=false\n")
        sys.exit(5)
    if args.expect_gsap == "no" and m.get("gsap_enabled"):
        sys.stderr.write("VERIFY_FAIL: expected GSAP-disabled package, got gsap_enabled=true\n")
        sys.exit(5)

    for fname, meta in m["files"].items():
        fpath = os.path.join(out_dir, fname)
        if not os.path.isfile(fpath):
            sys.stderr.write(f"VERIFY_FAIL: missing packaged file {fname}\n")
            sys.exit(3)
        actual = sha256_file(fpath)
        if actual != meta["sha256"]:
            sys.stderr.write(f"VERIFY_FAIL: SHA-256 mismatch for {fname}: expected {meta['sha256']}, got {actual}\n")
            sys.exit(4)

    # Verify scalar & simd128 top-level hashes match files dict
    for key in ("scalar", "simd128"):
        fn = m[key]["file"]
        if m[key]["sha256"] != m["files"][fn]["sha256"]:
            sys.stderr.write(f"VERIFY_FAIL: top-level {key}.sha256 disagrees with files[{fn}]\n")
            sys.exit(4)

    expect_gsap = "yes" if m["gsap_enabled"] else "no"
    # Read-only verification: write temporary inspector outputs to temp dir instead of mutating out_dir!
    with tempfile.TemporaryDirectory() as tmpd:
        s_info = run_inspector(root, os.path.join(out_dir, "gpui-c-scalar.wasm"), "no", expect_gsap, os.path.join(tmpd, "s.json"))
        v_info = run_inspector(root, os.path.join(out_dir, "gpui-c-simd128.wasm"), "yes", expect_gsap, os.path.join(tmpd, "v.json"))
        if set(s_info["exports"]) != set(v_info["exports"]):
            sys.stderr.write("VERIFY_FAIL: scalar and SIMD128 export sets diverge!\n")
            sys.exit(5)

    print(f"[web_verify] PASS: all {len(m['files'])} packaged files match SHA-256 and WASM ABI/SIMD/GSAP invariants.")


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    p_pkg = sub.add_parser("package")
    p_pkg.add_argument("--root", required=True)
    p_pkg.add_argument("--scalar-wasm", required=True)
    p_pkg.add_argument("--simd-wasm", required=True)
    p_pkg.add_argument("--out-dir", required=True)
    p_pkg.add_argument("--canonical-reports", action="store_true")

    p_ver = sub.add_parser("verify")
    p_ver.add_argument("--root", required=True)
    p_ver.add_argument("--out-dir", required=True)
    p_ver.add_argument("--expect-gsap", choices=["yes", "no", "any"], default="any")

    args = ap.parse_args()
    if args.cmd == "package":
        cmd_package(args)
    else:
        cmd_verify(args)


if __name__ == "__main__":
    main()
