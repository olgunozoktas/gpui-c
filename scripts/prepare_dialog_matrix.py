"""Rebuild local-only dialog fixtures from pinned release and Pages objects."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

# Same pre-profile builder in both Dialog hosts and both Accordion source pins.
BUILDER_SHA256 = "c4694c4bbd35337200f77981bf746301d3cb8000b2562dd95b84d715c340dbe3"

ROOT = Path(__file__).resolve().parents[1]
RELEASES = ("ae9646be54ee7097fcd069e7e52d64d4aa3be9dd", "671be4bd4006cdf8c259fb6b2d5ba779c1375398")
PAGES = ("5dcf1c60442af0656ad0df4b1a1b19ae3f1b6976", "8a7f58e6628b328c4fb1f88278bf7dd2f41a0ab0")


def historical_builder(source):
    """Load only the audited fixture builder, without importing it as package_web."""
    path = source / "scripts/package_web.py"
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != BUILDER_SHA256:
        raise ValueError("Unexpected historical package builder digest")
    # Execute the exact bytes checked above, without a second read or a .pyc.
    scope = {"__name__": "_historical_package_web", "__file__": str(path)}
    exec(compile(data, str(path), "exec"), scope)
    return scope["build_package"]


def extract(revision, destination, *paths):
    destination.mkdir()
    archive = subprocess.check_output(["git","archive",revision,*paths], cwd=ROOT)
    subprocess.run(["tar","-xf","-"], input=archive, cwd=destination, check=True)


def verify_renderer(path, release):
    meta = json.loads((path / "provenance.json").read_text())
    if meta["source_revision"] != release:
        raise ValueError("Wrong Pages release")
    required = {"gpui-c.js", "gpui-c.d.ts", "gpui-c-scalar.wasm", "gpui-c-simd128.wasm",
                "inspect-scalar.json", "inspect-simd128.json", "ui_font.OFL.txt"}
    if set(meta["artifacts"]) != required:
        raise ValueError("Unexpected historical artifact inventory")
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


def build_site(host, package, destination):
    for tool, options in (("build_docs_site", ["--web-dist", package, "--out-dir", destination]),
                          ("verify_docs_site", ["--site-dir", destination])):
        subprocess.run([sys.executable, host / f"scripts/{tool}.py", "--root", host,
                        "--base-path", "/gpui-c/", *options], check=True)


def prepare(out, historical_pair=False):
    if out.resolve().is_relative_to(ROOT):
        raise ValueError("Place fixtures outside the repository")
    out.mkdir()
    extract("eb67edeace3099e52892521d32416eb7c47716cb", out/"base")
    if historical_pair:
        extract("7cc17cb605ae751b4c4104e75d8b7d918927b923", out / "candidate")
        base = verify_renderer(out / "base/wasm", "215779e56f2b1c9b087f522010194d7eb8a1f6f1")
        candidate = verify_renderer(out / "candidate/wasm", "5cc5c97b01e420feb1381a68c26cdb88cb55c894")
        for binary in ("gpui-c-scalar.wasm", "gpui-c-simd128.wasm"):
            if base["artifacts"][binary] != candidate["artifacts"][binary]:
                raise ValueError("Dialog comparison needs identical renderer binaries")
    with TemporaryDirectory() as temp:
        work = Path(temp)
        for i in range(2):
            extract(RELEASES[i], work/f"h{i}")
            extract(PAGES[i], work/f"r{i}", "wasm")
        for h in range(2):
            build_package = historical_builder(work / f"h{h}")
            for r in range(2):
                host, renderer = work/f"h{h}", work/f"r{r}"/"wasm"
                name = f"h{h}r{r}"
                package = work/name
                package.mkdir()
                meta = verify_renderer(renderer, RELEASES[r])
                build_package(str(host), str(package), str(renderer/"gpui-c-scalar.wasm"),
                              str(renderer/"gpui-c-simd128.wasm"), meta["scalar_meta"],
                              meta["simd128_meta"], f"fixture-host-{RELEASES[h]}-renderer-{RELEASES[r]}")
                for file in ("gpui-c.js","gpui-c.d.ts","gpui-c-scalar.wasm","gpui-c-simd128.wasm"):
                    source = renderer if file.endswith(".wasm") else host/"wasm"
                    if (source/file).read_bytes() != (package/file).read_bytes():
                        raise ValueError("Unexpected package content")
                build_site(host, package, out / name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("directory", type=Path, help="New directory outside the repo")
    parser.add_argument("--historical-pair", action="store_true", help="Include the original #69 candidate")
    args = parser.parse_args()
    prepare(args.directory.resolve(), args.historical_pair)
