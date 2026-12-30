"""Interleave short redraw and lifecycle blocks within one Chromium page."""
import argparse
import json
from pathlib import Path
import shutil

from bench_gsap_arena import LOAD, SNAPSHOT, encoded, inspect_wasm, sync_playwright

MEASURE = """([order, expected, blocks, idleSteps])=>{
 const runs = [], state = {};
 function mount(e) {
   const h=e.gpui_web_create(760,320,1);
   if(!h || e.gpui_web_select_scene(h,1)<0 || e.gpui_web_step(h,16)!==1)
     throw Error("mount");
   return h;
 }
 for (const name of order) {
   const e=globalThis[name];
   const h=mount(e);
   if(e.gpui_web_fb_hash_lo(h)!==expected) throw Error("initial frame");
   state[name]={e,h,t:16};
 }
 for(let i=-4;i<blocks;i++){
   const row={};
   for(const name of (i%2 ? [...order].reverse() : order)){
     const s=state[name], e=s.e, h=s.h;
     const begin=performance.now();
     for(let j=0;j<96;j++){
       if(j%8===0 && e.gpui_web_action(h,2)<0) throw Error("action");
       const rc=e.gpui_web_step(h,s.t+=16);
       if(rc<0 || !(rc&1) || e.gpui_web_last_frame_allocs(h)) throw Error("redraw");
     }
     const active=(performance.now()-begin)*1e6/96;
     const hash=e.gpui_web_fb_hash_lo(h);
     // Keep one identical live dashboard on both sides.
     const start=performance.now();
     for(let j=0;j<8;j++) e.gpui_web_destroy(mount(e));
     const lifecycle=(performance.now()-start)*1e6/8;
     if(!(active>0 && lifecycle>0)) throw Error("timer");
     const r=mount(e), skips=e.gpui_web_idle_skips(r);
     const ids=()=>Array.from({length:e.gpui_web_a11y_count(r)},(_,j)=>
         String(e.gpui_web_a11y_id(r,j))).join(",");
     const initial=ids();
     let status=0;
     const tick=performance.now();
     for(let j=0;j<idleSteps;j++) status|=e.gpui_web_step(r,32+16*j);
     const idle=(performance.now()-tick)*1e6/idleSteps;
     if(status || !(idle>0) || e.gpui_web_idle_skips(r)-skips!==idleSteps ||
        e.gpui_web_gsap_active_tweens(r) || e.gpui_web_fb_hash_lo(r)!==expected ||
        ids()!==initial || e.gpui_web_last_frame_allocs(r)) throw Error("idle changed");
     if(e.gpui_web_action(r,2)<0 || e.gpui_web_step(r,32+16*idleSteps)!==3 ||
        !e.gpui_web_gsap_active_tweens(r)) throw Error("wake");
     e.gpui_web_destroy(r);
     row[name]={active,lifecycle,idle,hash};
   }
   if(row.a.hash!==row.b.hash) throw Error("frame mismatch");
   if(i>=0) runs.push(row);
 }
 for(const {e,h} of Object.values(state)) e.gpui_web_destroy(h);
 return runs;
}"""


def compare(a, b, pairs, target="simd128", blocks=16):
    if pairs < 2 or pairs % 2 or blocks < 2 or blocks % 2:
        raise ValueError("Use an even number of pairs and blocks")
    modules = {}
    data = dict(modules={}, target=target, idle_steps=32768, warmup=4, blocks=blocks, redraws=96, lifecycles=8, visits=[])
    reference = json.loads((Path(__file__).resolve().parents[1] /
                            "reports/benchmarks/gsap-cache.json").read_text())["snapshot"]
    for key, folder in (("a", a), ("b", b)):
        path = folder / f"gpui-c-{target}.wasm"
        info = inspect_wasm(path)
        if info["memories"][0]["max_pages"] != 4096:
            raise ValueError("Unexpected ceiling")
        data["modules"][key] = info["sha256"]
        modules[key] = encoded(path)
    with sync_playwright() as pw:
        for i in range(pairs):
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            data["browser"] = browser.version
            page = browser.new_page()
            order = ["b", "a"] if i % 2 else ["a", "b"]
            for key in order:
                page.evaluate(LOAD, [key, modules[key]])
                if page.evaluate("id=>globalThis[id].gpui_web_has_simd128()", key) != (target == "simd128"):
                    raise ValueError("Unexpected SIMD configuration")
                if page.evaluate(SNAPSHOT, key) != reference:
                    raise ValueError("Reference trace changed")
            rows = page.evaluate(MEASURE, [order, reference[0][1], blocks, data["idle_steps"]])
            data["visits"].append(dict(order=order, rows=rows))
            browser.close()
    return data


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("a", type=Path)
    cli.add_argument("b", type=Path)
    cli.add_argument("--pairs", type=int, default=10)
    cli.add_argument("--target", choices=("scalar", "simd128"), default="simd128")
    cli.add_argument("--blocks", type=int, default=16)
    args = cli.parse_args()
    print(json.dumps(compare(**vars(args)), allow_nan=False))
