"""Diagnostic only. Sample a local WASM dashboard with Chromium's CPU profiler."""
from collections import Counter
import json
from pathlib import Path
import shutil
import argparse

from bench_gsap_arena import LOAD, encoded, inspect_wasm, sync_playwright

# Deliberately isolate sustained redraws from short gestures and repeated startup.
WORK = """([kind,n])=>{
    const e=globalThis.scene;
    function start(){
        const h=e.gpui_web_create(760,320,1);
        if(!h || e.gpui_web_select_scene(h,1)<0 || e.gpui_web_step(h,16)!==1)
            throw Error('setup');
        return h;
    }
    if(kind==='lifecycle'){
        for(let i=0;i<n;i++) e.gpui_web_destroy(start());
        return n;
    }
    const h=start();
    if(kind==='idle'){
        const initial=e.gpui_web_fb_hash_lo(h), before=e.gpui_web_idle_skips(h);
        let status=0;
        for(let i=0;i<n;i++) status|=e.gpui_web_step(h,32+i*16);
        if(status || e.gpui_web_idle_skips(h)-before!==n ||
           e.gpui_web_fb_hash_lo(h)!==initial) throw Error('idle');
        e.gpui_web_destroy(h);
        return n;
    }
    for(let i=0;i<n;i++){
        if(i%8===0 && e.gpui_web_action(h,2)<0) throw Error('action');
        const rc=e.gpui_web_step(h,32+i*16);
        if(rc<0 || !(rc&1) || e.gpui_web_last_frame_allocs(h)) throw Error('frame');
    }
    const result=e.gpui_web_fb_hash_lo(h);
    e.gpui_web_destroy(h);
    return result;
}"""


def profile(folder, target="simd128", idle_only=False):
    path = folder / f"gpui-c-{target}.wasm"
    result = {"target": target, "sha256": inspect_wasm(path)["sha256"], "interval_us": 100}
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        result["browser"] = browser.version
        phases = (("idle", 4194304),) if idle_only else (("redraw", 4096), ("lifecycle", 512))
        for phase, count in phases:
            page = browser.new_page()
            page.evaluate(LOAD, ["scene", encoded(path)])
            if (not page.evaluate("()=>scene.gpui_web_gsap_enabled()") or
                    page.evaluate("()=>scene.gpui_web_has_simd128()") != (target == "simd128")):
                raise ValueError("Wrong profile")
            page.evaluate(WORK, [phase, count // 8])
            session = page.context.new_cdp_session(page)
            session.send("Profiler.enable")
            session.send("Profiler.setSamplingInterval", {"interval": result["interval_us"]})
            session.send("Profiler.start")
            check = page.evaluate(WORK, [phase, count])
            raw = session.send("Profiler.stop")["profile"]
            session.detach()
            page.close()
            names = {node["id"]: node["callFrame"]["functionName"] for node in raw["nodes"]}
            hits = Counter(names[n] for n in raw["samples"])
            if not hits:
                raise RuntimeError("No samples")
            result[phase] = dict(iterations=count, check=check, samples=sum(hits.values()),
                                 self_samples=dict(hits.most_common()))
        browser.close()
    return result


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("folder", type=Path)
    cli.add_argument("--target", choices=("scalar", "simd128"), default="simd128")
    cli.add_argument("--idle-only", action="store_true")
    print(json.dumps(profile(**vars(cli.parse_args())), indent=2))
