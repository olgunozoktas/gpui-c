"""Cross two published adapters and renderer pairs on a frozen local Pages host."""
import argparse
import base64
import hashlib
import json
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory

from package_web import build_package
from prepare_dialog_matrix import ROOT, extract

PAGES = ("7cc17cb605ae751b4c4104e75d8b7d918927b923", "7105b235e7821f72f9312fe6d2fc602a0420c692")
RELEASES = ("5cc5c97b01e420feb1381a68c26cdb88cb55c894", "8e05e4f4394a057184ef0d5e9cd6ad4e1072ecc4")


def verify_renderer(path, release):
    meta = json.loads((path / "provenance.json").read_text())
    if meta["source_revision"] != release:
        raise ValueError("Wrong Pages release")
    for filename, digest in meta["artifacts"].items():
        if hashlib.sha256((path / filename).read_bytes()).hexdigest() != digest:
            raise ValueError(f"Digest mismatch for {filename}")
    for variant in ("scalar", "simd128"):
        info = meta[variant + "_meta"]
        binary = f"gpui-c-{variant}"
        if (info["variant"] != binary or info["git_revision"] != release or
                info["simd128"] != (variant == "simd128") or not info["gsap_enabled"] or
                info["sha256"] != meta["artifacts"][binary + ".wasm"]):
            raise ValueError(f"Wrong {variant} metadata")
    return meta


def prepare(out):
    if out.resolve().is_relative_to(ROOT):
        raise ValueError("Place fixtures outside the repository")
    out.mkdir()
    with TemporaryDirectory() as temp:
        work = Path(temp)
        host, newer = work / "host", work / "newer"
        extract(PAGES[0], host)
        extract(PAGES[1], newer, "wasm")
        # Only the top-level module has script SRI. Its imported adapter is
        # covered by package digests, so the host and SRI stay byte-identical.
        html = (host / "components/accordion/index.html").read_text()
        for asset in ("docs-app.js", "styles.css"):
            digest = hashlib.sha384((host / "assets" / asset).read_bytes()).digest()
            if f'assets/{asset}" integrity="sha384-{base64.b64encode(digest).decode()}"' not in html:
                raise ValueError(f"Wrong host integrity for {asset}")

        renderers = (host / "wasm", newer / "wasm")
        metadata = [verify_renderer(path, RELEASES[i]) for i, path in enumerate(renderers)]
        source = work / "source"
        extract(RELEASES[0], source, "scripts/inspect_wasm.py", "src/text/ui_font.OFL.txt",
                "deps/manifest.json")
        (source / "wasm").mkdir()
        for j, adapter in enumerate(renderers):
            for file in ("gpui-c.js", "gpui-c.d.ts"):
                shutil.copyfile(adapter / file, source / "wasm" / file)
            for w, renderer in enumerate(renderers):
                site = out / f"j{j}w{w}"
                shutil.copytree(host, site, ignore=lambda path, names: ["wasm"] if Path(path) == host else [])
                # The host embeds independent SHA-256 pins. Change only these
                # literals and the corresponding script integrity attributes.
                if w:
                    js = site/"assets/docs-app.js"
                    before = after = js.read_bytes()
                    for binary in ("gpui-c-scalar.wasm","gpui-c-simd128.wasm"):
                        old,new = [m["artifacts"][binary].encode() for m in metadata]
                        if after.count(old) != 1:
                            raise ValueError("Unexpected host pin count")
                        after = after.replace(old,new)
                    js.write_bytes(after)
                    old,new = [base64.b64encode(hashlib.sha384(buf).digest()) for buf in (before,after)]
                    for page in site.rglob("*.html"):
                        content = page.read_bytes()
                        if old in content:
                            page.write_bytes(content.replace(old,new))
                    if new not in (site/"components/accordion/index.html").read_bytes():
                        raise ValueError("Missing updated SRI")
                package = site / "wasm"
                package.mkdir()
                meta = metadata[w]
                build_package(str(source), str(package), str(renderer / "gpui-c-scalar.wasm"),
                              str(renderer / "gpui-c-simd128.wasm"), meta["scalar_meta"],
                              meta["simd128_meta"], f"fixture-js-{RELEASES[j]}-wasm-{RELEASES[w]}")
                for file in ("gpui-c.js", "gpui-c-scalar.wasm", "gpui-c-simd128.wasm"):
                    expected = metadata[j if file.endswith(".js") else w]["artifacts"][file]
                    if hashlib.sha256((package / file).read_bytes()).hexdigest() != expected:
                        raise ValueError(f"Unexpected {file} in {site}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="New directory outside the repo")
    prepare(parser.parse_args().directory.resolve())
