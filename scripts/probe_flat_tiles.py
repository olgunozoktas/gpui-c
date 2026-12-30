"""Measure eligibility on the baseline dashboard. Never link counters into releases."""
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

from profile_dashboard import WORK, LOAD, encoded, sync_playwright

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build/web-simd128-gsap"
COUNTERS = """
static unsigned counts[6];
unsigned probe(unsigned i) { return counts[i]; }
"""
PROBE = """
    float l = fabsf((float)rx0 + 0.5f - cx);
    float rgt = fabsf((float)(rx1 - 1) + 0.5f - cx);
    float edge = (l > rgt ? l : rgt) - hx_r;
    bool eligible = edge <= 0 && edge - rad <= -(bw > 0.5f ? bw : 0.5f);
    counts[0]++;
    counts[1] += eligible;
    counts[2] += ry1 - ry0;
    if (eligible) counts[3] += ry1 - ry0;
    for (int y = ry0; y < ry1; ++y) {
        float offset = fabsf((float)y + 0.5f - cy) - hy_r;
        if (offset > 0 && offset < rad + 0.5f) {
            counts[4]++;
            counts[5] += eligible;
        }
    }
"""


def run():
    source = (ROOT / "src/renderer/sw_renderer.c").read_text()
    anchor = "    /* Safe clamped interior SIMD band"
    if source.count(anchor) != 1:
        raise ValueError("Expected baseline rounded quad")
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / "probe.c"
        src.write_text(COUNTERS + source.replace(anchor, PROBE + anchor))
        out = Path(tmp) / "probe.wasm"
        objs = BUILD / "CMakeFiles/gpui_web_module.dir"
        subprocess.run([
            "clang", "--target=wasm32-unknown-unknown", "-std=c23", "-O3", "-DNDEBUG",
            "-nostdlib", "-fvisibility=hidden", "-ffunction-sections", "-fdata-sections",
            "-fno-strict-overflow", "-mbulk-memory", "-msimd128", "-Iwasm/include",
            "-Iinclude", "-Isrc", "-DGPUI_WEB_BUILD=1", "-DGPUI_HAS_GSAP=1",
            "-Wl,--no-entry,--gc-sections,--export-dynamic,--export=probe,--export=malloc,--export=free",
            "-Wl,--allow-undefined-file=wasm/imports.syms",
            "-Wl,--initial-memory=16777216,--max-memory=268435456",
            src, objs / "wasm/wasm_libc.c.obj", objs / "wasm/gpui_wasm_exports.c.obj",
            objs / "examples/animated_dashboard_scene.c.obj", BUILD / "libgpui_c.a", "-o", out,
        ], cwd=ROOT, check=True)
        with sync_playwright() as pw:
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            page = browser.new_page()
            page.evaluate(LOAD, ["scene", encoded(out)])
            check = page.evaluate(WORK, ["redraw", 96])
            counts = page.evaluate("()=>Array.from({length:6},(_,i)=>scene.probe(i))")
            browser.close()
    return dict(redraws=96, initial=1, hash=check, tiles=counts[:2],
                rows=counts[2:4], arc_rows=counts[4:])


if __name__ == "__main__":
    print(json.dumps(run()))
