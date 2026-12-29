#!/usr/bin/env python3
"""Rebuild the two published GSAP scalar modules and time the editor switch loop.

Run with an output directory, Clang/LLD 19.1.7 on PATH and both main and
gh-pages histories available locally. Only the temporary copies are patched.
For a rendered switch step, env.now_ms sees step start, loop start, loop end,
software raster start, raster end and step end. The loop includes separators,
labels and agent emission. These probes are for measurement only.
"""

import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
PRESET = "web-scalar-gsap"
MODULE = "gpui-c-scalar.wasm"
REVISIONS = (
    ("old", "8431de7f7880eda53a18bdefb41bc56fdb4c0914", "32d56ba97c74efea04e6be0cae34d33e17153ce4"),
    ("new", "ea0077142646e5ee3248af57d539796580333d6e", "f516bef57a05c3db42eb91eb7004022ea3daaf66"),
)


def instrument(exports):
    source = exports.read_text()
    case = source.index("case COMP_SWITCH: {")
    start = source.index("            for (unsigned i = 0; i < 3; ++i) {", case)
    end = source.index("            break;", case)
    if "gpui_kit_switch(" not in source[start:end]:
        raise ValueError("Expected the three editor switches in the marked loop")
    # The checkbox scene shares this case. Leave its clock sequence unchanged.
    marker = "            if (toggle) (void)gpui_time_now_ns();\n"
    exports.write_text(source[:start] + marker + source[start:end] + marker + source[end:])


def build(root, revision, published):
    paths = ["CMakeLists.txt", "CMakePresets.json", "cmake", "deps", "examples",
             "include", "scripts", "src", "wasm"]
    archive = subprocess.check_output(["git", "archive", revision, *paths], cwd=ROOT)
    subprocess.run(["tar", "-xf", "-"], cwd=root, input=archive, check=True)
    subprocess.run(["./scripts/prepare_deps.sh"], cwd=root, check=True,
                   env=dict(os.environ, GPUI_OFFLINE="1", GPUI_MANIFEST=str(root / "deps/manifest.json")))
    subprocess.run(["cmake", "--preset", PRESET], cwd=root, check=True)
    compile_module = ["cmake", "--build", "--preset", PRESET, "--target", "gpui_web_module"]
    subprocess.run(compile_module, cwd=root, check=True)
    module = root / "build" / PRESET / MODULE
    original = module.read_bytes()
    reference = subprocess.check_output(["git", "show", f"{published}:wasm/{MODULE}"], cwd=ROOT)
    digest = hashlib.sha256(original).hexdigest()
    if original != reference:
        raise SystemExit(f"{revision} rebuilt as {digest}, expected {hashlib.sha256(reference).hexdigest()}")
    print(f"{revision} matches {published} ({digest})", flush=True)

    instrument(root / "wasm/gpui_wasm_exports.c")
    subprocess.run(compile_module, cwd=root, check=True)
    probe = module.read_bytes()
    if probe == original:
        raise SystemExit("Instrumentation did not change the module")
    return probe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    output = parser.parse_args().output
    output.mkdir(parents=True, exist_ok=True)
    for label, revision, published in REVISIONS:
        with tempfile.TemporaryDirectory() as directory:
            probe = build(Path(directory), revision, published)
        path = output / f"{label}-probe.wasm"
        path.write_bytes(probe)
        print(f"{hashlib.sha256(probe).hexdigest()}  {path}", flush=True)


if __name__ == "__main__":
    main()
