#!/usr/bin/env python3
"""
GPUI-C Web Package & Verification Tool (Node-free, stdlib-only).
Combines matching scalar + SIMD128 WASM builds of the same revision & GSAP config,
stages output in a temporary directory, verifies binary invariants via inspect_wasm.py,
emits per-distribution SBOM & provenance without clobbering sibling configs,
and supports read-only verification with explicit --expect-gsap enforcement.
"""
import argparse
from contextlib import contextmanager
from pathlib import Path
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile


@contextmanager
def staged_output(destination, root, inputs, *, site=False):
    """Publish only completed builds, replacing only recognized GPUI output."""
    dest = Path(destination)
    protected = [Path(p).resolve() for p in (root, *inputs)]
    resolved = dest.resolve()
    if dest.is_symlink() or any(resolved == p or resolved in p.parents for p in protected):
        raise SystemExit(f"Refusing to replace input directory or symlink: {dest}")
    dest.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".gpui-stage-", dir=dest.parent) as temp:
        stage = Path(temp) / "new"
        stage.mkdir()
        yield str(stage)
        if dest.exists() and any(dest.iterdir()):
            marker = dest / ("assets/catalog.json" if site else "manifest.json")
            metadata = json.loads(marker.read_text(encoding="utf-8")) if marker.is_file() else {}
            if metadata.get("project") != "gpui-c":
                raise SystemExit(f"Refusing to replace unrelated directory: {dest}")
            # Permit old component routes to disappear when the catalog changes.
            known = {p.relative_to(stage) for p in stage.rglob("*")}
            if site:
                for component in metadata["components"]:
                    route = Path(component["route"]) / "index.html"
                    known.update((route, *route.parents))
            for path in dest.rglob("*"):
                if path.is_symlink() or path.relative_to(dest) not in known:
                    raise SystemExit(f"Refusing to remove unrelated output: {path}")
        previous = Path(temp) / "previous"
        if dest.exists():
            dest.rename(previous)
        try:
            stage.rename(dest)
        except BaseException:
            if previous.exists():
                previous.rename(dest)
            raise


def sha256_file(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as fp:
        for chunk in iter(lambda: fp.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def valid_revision(value):
    return re.fullmatch(r"[0-9a-f]{40}(?:[0-9a-f]{24})?", value) is not None


def revision(root):
    # A vendored archive may live inside an unrelated repository. Worktrees
    # and submodules, on the other hand, use a .git file instead of a directory.
    if not (Path(root) / ".git").exists():
        return "unknown"
    try:
        value = subprocess.check_output(
            ["git", "-C", root, "rev-parse", "--verify", "HEAD^{commit}"], text=True).strip()
    except (OSError, subprocess.CalledProcessError) as error:
        raise SystemExit("Cannot determine the WebAssembly source revision. Check Git and HEAD.") from error
    if not valid_revision(value):
        raise SystemExit("Invalid Git revision")
    return value


def git_rev_with_dirty(root: str) -> str:
    rev = revision(root)
    if rev == "unknown":
        return rev
    try:
        dirty = subprocess.check_output(["git", "-C", root, "status", "--porcelain"])
    except (OSError, subprocess.CalledProcessError) as error:
        raise SystemExit("PACKAGE_FAIL: could not read Git status") from error
    return f"{rev}-dirty" if dirty else rev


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

    rev_str = git_rev_with_dirty(root)
    if scalar_meta.get("git_revision") != rev_str.removesuffix("-dirty"):
        sys.stderr.write("PACKAGE_FAIL: stale build revision. Rebuild both scalar and SIMD128 modules.\n")
        sys.exit(4)
    gsap_enabled = bool(scalar_meta.get("gsap_enabled"))
    verify_profile(root, gsap_enabled, scalar_meta, simd_meta)
    from component_contract import generated
    loader = (Path(root) / "wasm/gpui-c.js").read_text()
    components = json.loads((Path(root) / "docs/catalog.json").read_text())["components"]
    if generated(loader, components) != loader:
        sys.exit("PACKAGE_FAIL: run python3 scripts/component_contract.py to refresh the agent contract")
    with staged_output(out_dir, root, [scalar_src, simd_src]) as stage:
        sbom, prov = build_package(root, stage, scalar_src, simd_src, scalar_meta, simd_meta, rev_str)

        if revision(root) != scalar_meta["git_revision"]:
            sys.exit("PACKAGE_FAIL: revision changed during packaging. Rebuild both modules.")

    write_reports(root, gsap_enabled, sbom, prov, args.canonical_reports)
    print(f"[web_package] Packaged {out_dir} (gsap={gsap_enabled})")


def build_package(root, out_dir, scalar_src, simd_src, scalar_meta, simd_meta, rev_str):
    gsap_enabled = bool(scalar_meta.get("gsap_enabled"))
    expect_gsap = "yes" if gsap_enabled else "no"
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
    shutil.copyfile(os.path.join(root, "src", "text", "ui_font.OFL.txt"), os.path.join(out_dir, "ui_font.OFL.txt"))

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

    pkg_manifest = {
        "schema_version": 1,
        "project": "gpui-c",
        "version": "0.2.0",
        "git_revision": rev_str,
        "gsap_enabled": gsap_enabled,
        "gsap_profile": scalar_meta["gsap_profile"],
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
                    {"name": "gsap_profile", "value": scalar_meta["gsap_profile"]},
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
        "gsap_profile": scalar_meta["gsap_profile"],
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

    return sbom, prov


def write_reports(root, gsap_enabled, sbom, prov, canonical_reports):
    # Also write variant-specific reports under reports/ and canonical reports when --canonical-reports is set
    rep_dir = os.path.join(root, "reports")
    os.makedirs(rep_dir, exist_ok=True)
    suffix = "gsap" if gsap_enabled else "nogsap"
    with open(os.path.join(rep_dir, f"sbom-{suffix}.cdx.json"), "w", encoding="utf-8") as f:
        json.dump(sbom, f, indent=2, sort_keys=True)
    with open(os.path.join(rep_dir, f"provenance-{suffix}.json"), "w", encoding="utf-8") as f:
        json.dump(prov, f, indent=2, sort_keys=True)
    if canonical_reports:
        with open(os.path.join(rep_dir, "sbom.cdx.json"), "w", encoding="utf-8") as f:
            json.dump(sbom, f, indent=2, sort_keys=True)
        with open(os.path.join(rep_dir, "provenance.json"), "w", encoding="utf-8") as f:
            json.dump(prov, f, indent=2, sort_keys=True)


def verify_profile(root, enabled, *entries):
    deps = json.loads((Path(root) / "deps/manifest.json").read_text())
    pinned = next(d for d in deps["dependencies"] if d["name"] == "gsap-c")
    allowed = {"stock", pinned["compact_header_sha256"]} if enabled else {"disabled"}
    profiles = {entry.get("gsap_profile") for entry in entries}
    if len(profiles) != 1 or not profiles <= allowed:
        sys.exit("Unknown or inconsistent GSAP build profile")


def verify_revision(m, prov, properties):
    # Historical releases verify against their own source, never the local HEAD.
    source = prov.get("source_revision")
    if (not isinstance(source, str) or source != m.get("git_revision")
            or source != properties.get("git_revision")
            or (source != "unknown" and not valid_revision(source.removesuffix("-dirty")))):
        sys.exit("VERIFY_FAIL: invalid or inconsistent source revision")
    for variant in ("scalar_meta", "simd128_meta"):
        if prov[variant].get("git_revision") != source.removesuffix("-dirty"):
            sys.exit("VERIFY_FAIL: module revision differs from package source")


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

    prov = json.loads((Path(out_dir) / "provenance.json").read_text())
    sbom = json.loads((Path(out_dir) / "sbom.cdx.json").read_text())
    properties = {p["name"]: p["value"] for p in sbom["metadata"]["component"]["properties"]}
    verify_revision(m, prov, properties)
    verify_profile(root, m["gsap_enabled"], m, prov, properties, prov["scalar_meta"], prov["simd128_meta"])
    for variant in ("scalar", "simd128"):
        if prov[variant + "_meta"]["sha256"] != m[variant]["sha256"]:
            sys.exit("VERIFY_FAIL: module provenance digest mismatch")

    required = {"gpui-c-scalar.wasm", "gpui-c-simd128.wasm", "gpui-c.js",
                "gpui-c.d.ts", "ui_font.OFL.txt"}
    if not required.issubset(m["files"]) or any(
        m[key]["file"] != f"gpui-c-{key}.wasm" for key in ("scalar", "simd128")
    ):
        sys.exit("VERIFY_FAIL: missing required artifact or unexpected module filename")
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
