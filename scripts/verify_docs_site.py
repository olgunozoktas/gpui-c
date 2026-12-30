#!/usr/bin/env python3
"""
Strict Bidirectional Documentation & Catalog Verifier for GPUI-C (Zero Node.js).
Checks:
1. Every gpui_kit_* public function in include/gpui/kit.h is reconciled in docs/catalog.json.
2. Zero duplicate component IDs or routes.
3. Every route exists as a real static HTML file under _site/.
4. Zero inline <script>, zero remote CDN/http(s) asset links, strict CSP meta present.
5. .nojekyll, 404.html, sitemap.xml, and SHA-256 verified WASM manifest present.
6. Emits machine-readable reports/docs_coverage.json.
"""
import argparse
import base64
from pathlib import Path
import hashlib
import html
import json
import os
import re
import sys


def sha256_file(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as fp:
        for chunk in iter(lambda: fp.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True)
    ap.add_argument("--site-dir", required=True)
    ap.add_argument("--base-path", default="/gpui-c/")
    args = ap.parse_args()

    prefix = args.base_path.strip("/")
    args.base_path = f"/{prefix}/" if prefix else "/"
    root = os.path.abspath(args.root)
    site_dir = os.path.abspath(args.site_dir)
    errors = []

    catalog_path = os.path.join(root, "docs", "catalog.json")
    catalog_doc = json.load(open(catalog_path, "r", encoding="utf-8"))
    comps = catalog_doc["components"]
    from component_contract import generated
    with open(os.path.join(site_dir, 'wasm', 'gpui-c.js'), encoding='utf-8') as loader:
        source = loader.read()
    if generated(source, comps) != source:
        errors.append("Stale agent contract. Run python3 scripts/component_contract.py and repackage.")

    # 1. Reconcile all gpui_kit_* symbols from include/gpui/kit.h
    kit_h = open(os.path.join(root, "include", "gpui", "kit.h"), "r", encoding="utf-8").read()
    discovered_kit_syms = sorted(set(re.findall(r"\b(gpui_kit_[a-z0-9_]+)\s*\(", kit_h)))
    catalog_syms = set()
    failed_pages = set()
    duplicate_ids = set()
    ids_seen = set()
    routes_seen = set()

    for c in comps:
        before = len(errors)
        cid = c["id"]
        if cid in ids_seen:
            duplicate_ids.add(cid)
            errors.append(f"Duplicate catalog ID: {cid}")
        ids_seen.add(cid)

        route = c["route"]
        if route in routes_seen:
            errors.append(f"Duplicate route: {route}")
        routes_seen.add(route)

        for sym in c["symbols"]:
            catalog_syms.add(sym)

        hdr = os.path.join(root, c["header"])
        if not os.path.isfile(hdr):
            errors.append(f"Missing referenced header for {cid}: {c['header']}")
        exf = os.path.join(root, c["example_file"])
        if not os.path.isfile(exf):
            errors.append(f"Missing referenced example_file for {cid}: {c['example_file']}")

        page_path = os.path.join(site_dir, route, "index.html")
        present = os.path.isfile(page_path)
        if not present:
            errors.append(f"Missing generated HTML page for {cid}: {page_path}")

        else:
            page = Path(page_path).read_text(encoding="utf-8")
            groups = re.findall(r'<details class="ref-group" open>(.*?)</details>', page, re.S)
            if len(groups) != 1 or not re.search(
                rf'<a [^>]*data-gpui-id="nav-page-{re.escape(cid)}"[^>]*aria-current="page"', groups[0]
            ):
                errors.append(f"{cid} must be current in its expanded reference group")

        if present and c["browser_capable"]:
            expected = [f'data-gpui-scope="{cid}"', 'data-gpui-part="controls"']
            expected += [f'data-gpui-key="{p["key"]}"' for p in c["props"]]
            expected += [f'data-gpui-action="{a["id"]}"' for a in c.get("actions", [])]
            for marker in expected:
                if page.count(marker) != 1:
                    errors.append(f"{cid} needs exactly one {marker}")

        if len(errors) != before:
            failed_pages.add(os.path.normpath(page_path))

    # The guide inventory must track the canonical catalog even without JS.
    from platform_guides import PLATFORMS
    import subprocess
    subprocess.run([sys.executable, str(Path(root, "scripts/render_catalog.py")), "--check"], check=True)
    previews = {}
    for item in comps:
        if item["browser_capable"]:
            for prefix in ("", "light/"):
                filename = prefix + item["id"] + ".png"
                version = sha256_file(Path(root, "docs/previews", filename))
                published = Path(site_dir, "platforms/previews", filename)
                if not published.is_file() or sha256_file(published) != version:
                    errors.append(f"Stale published preview for {filename}")
                previews[filename] = version[:24]
    for slug in PLATFORMS:
        guide = Path(site_dir, "platforms", slug, "index.html").read_text()
        links = re.findall(r'<a href="\.\./\.\./([^"]+)" data-native-id="([^"]+)"', guide)
        if sorted(links) != sorted((c["route"], c["id"]) for c in comps):
            errors.append(f"Stale component inventory for {slug}")
        for filename, version in previews.items():
            attrs = ("data-light",) if filename.startswith("light/") else ("src", "data-dark")
            if any(guide.count(f'{attr}="../previews/{filename}?v={version}"') != 1 for attr in attrs):
                errors.append(f"Missing or duplicate {slug} preview for {filename}")

    missing_kit = [s for s in discovered_kit_syms if s not in catalog_syms]
    if missing_kit:
        errors.append(f"Public include/gpui/kit.h symbols missing from docs/catalog.json: {missing_kit}")

    # 2. Required GitHub Pages structural files
    for req in (".nojekyll", "404.html", "sitemap.xml", "index.html", "showcase/index.html",
                "animation-lab/index.html", "performance/index.html", "performance/live.js", "performance/pairs.js", "api/index.html",
                "assets/styles.css", "assets/theme.js", "assets/docs-app.js", "assets/search-index.json",
                "wasm/manifest.json", "wasm/gpui-c.js", "wasm/gpui-c-scalar.wasm", "wasm/gpui-c-simd128.wasm"):
        if not os.path.isfile(os.path.join(site_dir, req)):
            errors.append(f"Missing required site file: {req}")

    # 3. Verify EVERY WASM manifest entry + scalar/simd128 hashes inside _site/wasm/
    wman_path = os.path.join(site_dir, "wasm", "manifest.json")
    if os.path.isfile(wman_path):
        wman = json.load(open(wman_path, "r", encoding="utf-8"))
        files_map = wman.get("files", {})
        if not files_map:
            errors.append("_site/wasm/manifest.json has empty files map")
        for fname, finfo in files_map.items():
            fpath = os.path.join(site_dir, "wasm", fname)
            if not os.path.isfile(fpath):
                errors.append(f"Missing manifest file in _site/wasm/: {fname}")
                continue
            actual = sha256_file(fpath)
            expected = finfo.get("sha256")
            if actual != expected:
                errors.append(f"WASM integrity mismatch in _site/wasm/{fname}: {actual} != {expected}")
        for key, wfile in (("scalar", "gpui-c-scalar.wasm"), ("simd128", "gpui-c-simd128.wasm")):
            if key in wman and wfile in files_map:
                if wman[key].get("sha256") != files_map[wfile].get("sha256"):
                    errors.append(f"Manifest {key}.sha256 disagrees with files[{wfile}].sha256")

        worker = Path(site_dir) / "performance/pairs.js"
        live = Path(site_dir) / "performance/live.js"
        if worker.is_file() and live.is_file():
            if f"./pairs.js?v={sha256_file(worker)[:24]}" not in live.read_text():
                errors.append("Missing or stale dashboard worker version")
        loader = Path(site_dir) / "wasm/gpui-c.js"
        if loader.is_file():
            version = hashlib.sha384(loader.read_bytes()).hexdigest()[:24]
            pins = {key:wman.get(key, {}).get("sha256") for key in ("scalar", "simd128")}
            for entry in ("performance/pairs.js", "assets/docs-app.js", "ui-kit/demo.js"):
                module = Path(site_dir) / entry
                if not module.is_file():
                    errors.append(f"Missing loader consumer: {entry}")
                    continue
                source = module.read_text()
                if f'"../wasm/gpui-c.js?v={version}"' not in source:
                    errors.append(f"Missing or stale loader version in {entry}")
                if "loadGpuiWasmModule({trustedSha256:" + json.dumps(pins) not in source:
                    errors.append(f"Missing or stale WASM pins in {entry}")

    # 4. Scan EVERY generated HTML file for CSP, inline scripts, remote CDNs, and broken relative links
    html_count = 0
    for dirpath, _, filenames in os.walk(site_dir):
        for fn in filenames:
            if not fn.endswith(".html"):
                continue
            before = len(errors)
            html_count += 1
            full = os.path.join(dirpath, fn)
            rel_html = os.path.relpath(full, site_dir)
            text = open(full, "r", encoding="utf-8").read()

            if rel_html == "404.html":
                base = f'<base href="{html.escape(args.base_path)}">'
                if text.count(base) != 1 or text.index(base) > text.find('<link rel="stylesheet"'):
                    errors.append("404.html must set the project base before loading styles")
                if '<meta name="robots" content="noindex">' not in text or 'rel="canonical"' in text:
                    errors.append("404.html must be noindex without a canonical link")
                if 'aria-current="page"' in text:
                    errors.append("404.html must not select a sidebar page")

            if 'class="brand-ver"' in text and f'class="brand-ver">v{catalog_doc["version"]}</span>' not in text:
                errors.append(f"Incorrect release label in {rel_html}")
            if 'http-equiv="Content-Security-Policy"' not in text:
                errors.append(f"Missing CSP meta tag in {rel_html}")
            if "unsafe-inline" in text or re.search(r"<script(?![^>]*\bsrc=)", text, re.I):
                errors.append(f"Forbidden inline <script> or unsafe-inline in {rel_html}")
            if re.search(r'(?:src|href)="https?://(?!olgunozoktas\.github\.io)', text, re.I):
                errors.append(f"External third-party URL detected in {rel_html}")

            standalone = Path(rel_html).parts[0] == "ui"
            entries = set()
            for ref, attrs in re.findall(r'<(?:script(?: type="module")? src|link rel="(?:stylesheet|modulepreload)" href)="([^"]+)"([^>]*)>', text):
                path, _, query = ref.partition("?")
                asset = (Path(dirpath) / path).resolve()
                if not asset.is_relative_to(Path(site_dir).resolve()) or not asset.is_file():
                    errors.append(f"Unexpected asset in {rel_html}: {ref}")
                    continue
                entries.add(asset.relative_to(Path(site_dir).resolve()).as_posix())
                raw = hashlib.sha384(asset.read_bytes()).digest()
                if not standalone and query != "v=" + raw.hex()[:24]:
                    errors.append(f"Incorrect asset version in {rel_html}: {ref}")
                digest = base64.b64encode(raw).decode()
                if f'integrity="sha384-{digest}"' not in attrs:
                    errors.append(f"Incorrect integrity attribute in {rel_html}: {ref}")

            if not standalone:
                lab = Path(rel_html).as_posix() == "performance/index.html"
                needs_preload = 'id="gpui-demo-canvas"' in text and not lab
                if ("wasm/gpui-c.js" in entries) != needs_preload:
                    errors.append(f"Incorrect loader preload policy in {rel_html}")
                if lab and not {"performance/finder.js", "performance/finder.css"} <= entries:
                    errors.append("Missing performance finder assets")
                if lab and ('<template id="lab-controls"><script type="module" src="./live.js?v=' not in text
                            or "performance/live.js" not in entries):
                    errors.append("Missing deferred lab entry")
                for missing in sorted({"assets/styles.css", "assets/theme.js", "assets/docs-app.js"} - entries):
                    errors.append(f"Missing entry in {rel_html}: {missing}")

            # Verify local href/src targets resolve inside _site/
            for m in re.finditer(r'(?:href|src)="([^"]+)"', text):
                ref = m.group(1)
                if ref.startswith(("http://", "https://", "#", "mailto:", "data:")):
                    continue
                if ref.startswith(args.base_path):
                    sub = ref[len(args.base_path):].split("#")[0].split("?")[0]
                    target = os.path.join(site_dir, sub)
                else:
                    sub = ref.split("#")[0].split("?")[0]
                    target = os.path.normpath(os.path.join(dirpath, sub))
                if os.path.isdir(target):
                    target = os.path.join(target, "index.html")
                if not os.path.isfile(target):
                    errors.append(f"Broken local link in {rel_html}: {ref} -> {target}")

            if len(errors) != before:
                failed_pages.add(os.path.normpath(full))

    # 5. Verify zero unsafe DOM/code sinks in docs-app.js and gpui-c.js
    unsafe_sinks = ("innerHTML", "outerHTML", "insertAdjacentHTML", "document.write", "eval(", "new Function")
    from verify_kit import PUBLIC, SITE_FILES, KIT, verify
    from kit_modules import verify_runtime
    from kit_examples import EXAMPLES
    reviewed = verify()
    kit = Path(site_dir) / "ui-kit"
    hashes = json.loads((kit / "sha256.json").read_text())
    if set(hashes) != set(SITE_FILES):
        errors.append("Unexpected published UI kit inventory")
    for name in SITE_FILES:
        actual = sha256_file(kit / name)
        if hashes.get(name) != actual or (name != "demo.js" and reviewed[name] != actual):
            errors.append(f"Published UI kit digest mismatch: {name}")
    site = Path(site_dir)
    try:
        verify_runtime(KIT, kit / "modules", [
            (kit / "demo.js", "./modules/"),
            (site / "assets/docs-app.js", "../ui-kit/modules/"),
            (site / "showcase/scenes.js", "../ui-kit/modules/"),
            (site / "performance/finder.js", "../ui-kit/modules/"),
            (site / "performance/live.js", "../ui-kit/modules/"),
        ])
        verify_runtime(KIT, site / "ui/modules", [
            (site / "ui" / (slug + ".js"), "./modules/") for slug in ("docs", *EXAMPLES)
        ])
    except (ValueError, OSError) as error:
        errors.append(str(error))
    for js_rel in ("performance/finder.js", "showcase/scenes.js", "performance/live.js", "performance/pairs.js", "assets/theme.js", "assets/docs-app.js", "wasm/gpui-c.js", "ui-kit/demo.js",
                   *("ui-kit/" + name for name in PUBLIC if name.endswith(".js"))):
        jp = os.path.join(site_dir, js_rel)
        if os.path.isfile(jp):
            jt = open(jp, "r", encoding="utf-8").read()
            for sink in unsafe_sinks:
                if sink in jt:
                    errors.append(f"Forbidden unsafe sink '{sink}' found in {js_rel}")

    browser_capable = [c for c in comps if c["browser_capable"]]
    native_only = [c for c in comps if not c["browser_capable"]]
    reconciled_kit = len(discovered_kit_syms) - len(missing_kit)

    coverage = {
        "schema_version": 1,
        "status": "passed" if not errors else "failed",
        "discovered_kit_symbols": len(discovered_kit_syms),
        "reconciled_kit_symbols": reconciled_kit,
        "catalog_total": len(comps),
        "browser_capable_total": len(browser_capable),
        "native_only_total": len(native_only),
        "html_pages_verified": html_count,
        "errors": errors,
        "components": [
            {
                "id": c["id"],
                "name": c["name"],
                "route": c["route"],
                "browser_capable": c["browser_capable"],
                "scene_id": c["scene_id"],
                "platforms": c["platforms"],
                "static_verified": (
                    c["id"] not in duplicate_ids and
                    os.path.normpath(os.path.join(site_dir, c["route"], "index.html")) not in failed_pages
                ),
            }
            for c in comps
        ],
    }

    cov_path = os.path.join(root, "reports", "docs_coverage.json")
    os.makedirs(os.path.dirname(cov_path), exist_ok=True)
    with open(cov_path, "w", encoding="utf-8") as f:
        json.dump(coverage, f, indent=2, sort_keys=True)

    print(
        f"[docs_verify] html_pages={html_count}, catalog={len(comps)} "
        f"(browser_capable={len(browser_capable)}, native_only={len(native_only)}), "
        f"kit_symbols={reconciled_kit}/{len(discovered_kit_syms)}, errors={len(errors)}"
    )
    if errors:
        for e in errors:
            sys.stderr.write(f"ERROR: {e}\n")
        sys.exit(1)


if __name__ == "__main__":
    main()
