"""Rebuild local-only dialog fixtures from pinned release and Pages objects."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

from package_web import build_package

ROOT = Path(__file__).resolve().parents[1]
RELEASES = ("ae9646be54ee7097fcd069e7e52d64d4aa3be9dd", "671be4bd4006cdf8c259fb6b2d5ba779c1375398")
PAGES = ("5dcf1c60442af0656ad0df4b1a1b19ae3f1b6976", "8a7f58e6628b328c4fb1f88278bf7dd2f41a0ab0")


def extract(revision, destination, *paths):
    destination.mkdir()
    archive = subprocess.check_output(["git","archive",revision,*paths], cwd=ROOT)
    subprocess.run(["tar","-xf","-"], input=archive, cwd=destination, check=True)


def prepare(out):
    if out.is_relative_to(ROOT):
        raise ValueError("Place fixtures outside the repository")
    out.mkdir()
    extract("eb67edeace3099e52892521d32416eb7c47716cb", out/"base")
    with TemporaryDirectory() as temp:
        work = Path(temp)
        for i in range(2):
            extract(RELEASES[i], work/f"h{i}")
            extract(PAGES[i], work/f"r{i}", "wasm")
        for h in range(2):
            for r in range(2):
                host, renderer = work/f"h{h}", work/f"r{r}"/"wasm"
                name = f"h{h}r{r}"
                package = work/name
                package.mkdir()
                meta = json.loads((renderer/"provenance.json").read_text())
                if meta["source_revision"] != RELEASES[r]:
                    raise ValueError("Wrong renderer release")
                for filename, digest in meta["artifacts"].items():
                    if hashlib.sha256((renderer/filename).read_bytes()).hexdigest() != digest:
                        raise ValueError(filename)
                for variant in ("scalar","simd128"):
                    binary = f"gpui-c-{variant}"
                    info = meta[variant+"_meta"]
                    if (info["variant"] != binary or info["git_revision"] != RELEASES[r] or
                            info["simd128"] != (variant == "simd128") or not info["gsap_enabled"] or
                            info["sha256"] != meta["artifacts"][binary+".wasm"]):
                        raise ValueError("Mismatched renderer metadata")
                build_package(str(host), str(package), str(renderer/"gpui-c-scalar.wasm"),
                              str(renderer/"gpui-c-simd128.wasm"), meta["scalar_meta"],
                              meta["simd128_meta"], f"fixture-host-{RELEASES[h]}-renderer-{RELEASES[r]}")
                for file in ("gpui-c.js","gpui-c-scalar.wasm","gpui-c-simd128.wasm"):
                    source = host/"wasm" if file.endswith(".js") else renderer
                    if (source/file).read_bytes() != (package/file).read_bytes():
                        raise ValueError("Unexpected package content")
                for tool, options in (("build_docs_site",["--web-dist",package,"--out-dir",out/name]),
                                      ("verify_docs_site",["--site-dir",out/name])):
                    subprocess.run([sys.executable,host/f"scripts/{tool}.py","--root",host,
                                    "--base-path","/gpui-c/",*options], check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("directory", type=Path, help="New directory outside the repo")
    prepare(parser.parse_args().directory.resolve())
