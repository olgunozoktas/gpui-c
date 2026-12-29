"""Six fresh processes, one per permutation of the three GSAP revisions."""
import ctypes
import itertools
import json
import math
from pathlib import Path
import shutil
import subprocess
import sys

from bench_gsap_pair import (LOAD, MEASURE, SNAPSHOT, WARM, SAMPLES, encoded,
                             native, sync_playwright)

VERSIONS = {"old": "f234a8d2daaf633b45c752640926923e0777d1fb",
            "new": "67721f0c1a167711029aa153795e11fd6d399cbc",
            "cache": "dbd6da181e68a64580318af228b51c7c628762e2"}
CASES = {"idle": (0, 400000), "sparse": (8, 8192), "one": (512, 256),
         "four": (2048, 128), "five": (2560, 128), "lifecycle": (-1, 16)}
DASHBOARD = """([id,warm,n])=>{
    const e=globalThis[id], samples=[];
    let hash;
    for(let i=0;i<warm+n;i++){
        const h=e.gpui_web_create(760,320,1);
        if(!h || e.gpui_web_select_scene(h,1)<0 || e.gpui_web_step(h,16)!==1 || e.gpui_web_step(h,32)<0 || e.gpui_web_action(h,2)<0)
            throw Error("dashboard setup");
        const initial=e.gpui_web_fb_hash_lo(h) >>> 0;
        let rendered=1;
        const start=performance.now();
        for(let j=0;j<8;j++){
            const rc=e.gpui_web_step(h,48+16*j);
            rendered &= rc>0 && (rc&1);
        }
        const elapsed=performance.now()-start;
        const final=e.gpui_web_fb_hash_lo(h) >>> 0;
        if(!rendered || !e.gpui_web_gsap_active_tweens(h) || initial===final ||
           (hash!==undefined && final!==hash)) throw Error("dashboard parity");
        hash=final;
        e.gpui_web_destroy(h);
        if(i>=warm) samples.push(elapsed*1e6/8);
    }
    return [null,hash,samples];
}"""


def visit(root, order):
    result = {"order": order, "sizes": {}, "results": {}}
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        result["browser"] = browser.version
        page = browser.new_page()
        libs = {}
        for v in order:
            folder = root / v
            manifest = json.loads((folder / "deps/manifest.json").read_text())
            if manifest["dependencies"][0]["revision"] != VERSIONS[v]:
                raise ValueError("unexpected revision")
            libs[v] = ctypes.CDLL(str(folder / "native.so"))
            libs[v].finish_host.restype = ctypes.c_double
            for target in ("scalar", "simd128"):
                path = folder / "build" / f"web-{target}-gsap" / f"gpui-c-{target}.wasm"
                result["sizes"].setdefault(target, {})[v] = path.stat().st_size
                scene = "scene_" + v + target
                page.evaluate(LOAD, [scene, encoded(path)])
                frames = page.evaluate(SNAPSHOT, scene)
                if frames != result.setdefault("snapshot", frames):
                    raise ValueError("frame or agent divergence")
                page.evaluate(LOAD, [v + target, encoded(folder / f"{target}.wasm")])
        for target in ("native", "scalar", "simd128"):
            cases = result["results"][target] = {}
            for name, (count, batch) in CASES.items():
                cases[name] = {}
                for v in order:
                    cases[name][v] = (native(libs[v], count, batch) if target == "native" else
                                      page.evaluate(MEASURE, [v + target, count, batch, WARM, SAMPLES]))
            if target != "native":
                cases["dashboard"] = {
                    v: page.evaluate(DASHBOARD, ["scene_" + v + target, WARM, SAMPLES])
                    for v in order}
        browser.close()
    return result


def compare(root):
    data = dict(versions=VERSIONS, cases=CASES, warmup=WARM, samples=SAMPLES,
                dashboard_frames=8, visits=[],
                native_bytes={v: json.loads((root / v / "sizes.json").read_text()) for v in VERSIONS})
    checks = {}
    for order in itertools.permutations(VERSIONS):
        row = json.loads(subprocess.check_output([sys.executable, __file__, root, *order]))
        for field in ("browser", "sizes", "snapshot"):
            value = row.pop(field)
            if data.setdefault(field, value) != value:
                raise ValueError(field)
        for cases in row["results"].values():
            for name, versions in cases.items():
                for peak, checksum, timings in versions.values():
                    if (checksum < 0 or checks.setdefault(name, checksum) != checksum or
                            (name != "dashboard" and peak <= 0) or len(timings) != SAMPLES or
                            not all(math.isfinite(t) and t > 0 for t in timings)):
                        raise ValueError((name, peak, checksum))
        data["visits"].append(row)
    return data


if __name__ == "__main__":
    directory = Path(sys.argv[1]).resolve()
    print(json.dumps(compare(directory) if len(sys.argv) == 2 else visit(directory, sys.argv[2:]),
                     allow_nan=False))
