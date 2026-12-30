"""Cross two published adapters and renderer pairs on a frozen local Pages host."""
import argparse
import base64
import hashlib
import json
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory

from prepare_dialog_matrix import ROOT, build_site, extract, historical_builder, verify_renderer

PAGES = ("7cc17cb605ae751b4c4104e75d8b7d918927b923", "7105b235e7821f72f9312fe6d2fc602a0420c692")
RELEASES = ("5cc5c97b01e420feb1381a68c26cdb88cb55c894", "8e05e4f4394a057184ef0d5e9cd6ad4e1072ecc4")


MERGE_PAGES = ("83d9fc5104516f71f1d82243a5f26973aa6522bd", "c92f95f29281cc96bbfba3d359153f37def33cc7")
MERGE_RELEASES = ("80fc0cf553050fec721eda1dfd28bc0210b74b24", "62611fb3c2e4f5deacfc1712dbda4f2e5d33af93")


def original_pair(work, out):
    # #72 shipped its benchmark report before the merged Pages deployment.
    # Recover the matching source adapter with the identical #71 binaries.
    extract(MERGE_PAGES[0], out / "base")
    renderer = out / "base/wasm"
    verify_renderer(renderer, MERGE_RELEASES[0])
    release = "81254df49c8e8b785f71554a77d2902072fe4275"
    host, package = work / "candidate-host", work / "candidate-package"
    extract(release, host)
    extract("200a6975974e17c560bb1bc54b78688dcf975e3c", work / "record", "reports/provenance-gsap.json")
    record = json.loads((work / "record/reports/provenance-gsap.json").read_text())
    if record["source_revision"] != release:
        raise ValueError("Unexpected #72 release")
    package.mkdir()
    historical_builder(host)(str(host), str(package), str(renderer / "gpui-c-scalar.wasm"),
                             str(renderer / "gpui-c-simd128.wasm"), record["scalar_meta"],
                             record["simd128_meta"], "fixture-replay-" + release)
    if json.loads((package / "provenance.json").read_text())["artifacts"] != record["artifacts"]:
        raise ValueError("Reconstructed #72 artifact mismatch")
    build_site(host, package, out / "candidate")


def prepare(out, merged=False, historical_pair=False):
    if historical_pair and merged:
        raise ValueError("Select one historical comparison")
    pages, releases = (MERGE_PAGES, MERGE_RELEASES) if merged else (PAGES, RELEASES)
    if out.resolve().is_relative_to(ROOT):
        raise ValueError("Place fixtures outside the repository")
    out.mkdir()
    if merged:
        extract(pages[0], out / "base")
        extract(pages[1], out / "candidate")
        verify_renderer(out / "base/wasm", releases[0])
        verify_renderer(out / "candidate/wasm", releases[1])
    with TemporaryDirectory() as temp:
        work = Path(temp)
        if historical_pair:
            original_pair(work, out)
        host, newer = work / "host", work / "newer"
        extract(pages[0], host)
        extract(pages[1], newer, "wasm")
        # Only the top-level module has script SRI. Its imported adapter is
        # covered by package digests, so the host and SRI stay byte-identical.
        html = (host / "components/accordion/index.html").read_text()
        for asset in ("docs-app.js", "styles.css"):
            digest = hashlib.sha384((host / "assets" / asset).read_bytes()).digest()
            if f'assets/{asset}" integrity="sha384-{base64.b64encode(digest).decode()}"' not in html:
                raise ValueError(f"Wrong host integrity for {asset}")

        renderers = (host / "wasm", newer / "wasm")
        metadata = [verify_renderer(path, releases[i]) for i, path in enumerate(renderers)]
        source = work / "source"
        extract(releases[0], source, "scripts/inspect_wasm.py", "src/text/ui_font.OFL.txt",
                "deps/manifest.json", "scripts/package_web.py")
        build_package = historical_builder(source)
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
                              meta["simd128_meta"], f"fixture-js-{releases[j]}-wasm-{releases[w]}")
                for file in ("gpui-c.js", "gpui-c-scalar.wasm", "gpui-c-simd128.wasm"):
                    expected = metadata[w if file.endswith(".wasm") else j]["artifacts"][file]
                    if hashlib.sha256((package / file).read_bytes()).hexdigest() != expected:
                        raise ValueError(f"Unexpected {file} in {site}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="New directory outside the repo")
    pairs = parser.add_mutually_exclusive_group()
    pairs.add_argument("--historical-pair", action="store_true", help="Reconstruct the original #72 comparison")
    pairs.add_argument("--merged", action="store_true", help="Cross #75 inputs and include both published sites")
    args = parser.parse_args()
    prepare(args.directory.resolve(), args.merged, args.historical_pair)
