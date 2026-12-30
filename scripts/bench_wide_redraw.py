"""Compare pinned GSAP packages, including same-build controls."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import shutil
import sys

from bench_gsap_pair import LOAD, encoded, sync_playwright

from wide_redraw_report import CASES, ORDER, PINS

RUN = """([scene,width,blocks=8]) => {
 const height=720;
 const states=[window.left,window.right].map(e=>{
   const h=e.gpui_web_create_scene(width,height,1,scene);
   if (!h || e.gpui_web_step(h,16)<1 || e.gpui_web_fb_width(h)!==width ||
       e.gpui_web_fb_height(h)!==height || e.gpui_web_frame_count(h)!==1) throw Error("mount");
   return {e,h,t:16};
 });
 const check=()=>{
   const [a,b]=states.map(({e,h})=>{
     const ptr=e.gpui_web_fb_ptr(h);
     if(!ptr) throw Error("no pixels");
     const ids=Array.from({length:e.gpui_web_a11y_count(h)},(_,i)=>String(e.gpui_web_a11y_id(h,i)));
     return {pixels:new Uint32Array(e.memory.buffer,ptr,width*height),ids};
   });
   if(JSON.stringify(a.ids)!==JSON.stringify(b.ids)) throw Error("semantic mismatch");
   for(let i=0;i<a.pixels.length;i++) if(a.pixels[i]!==b.pixels[i]) throw Error("pixel "+i);
   return a.ids.length;
 };
 const nodes=check(), times=[];
 let early;
 for(let i=-2;i<blocks;i++) {
   const us=[];
   for(const slot of i%2 ? [1,0] : [0,1]){
     const s=states[slot], {e,h}=s;
     const before=e.gpui_web_frame_count(h);
     const start=performance.now();
     if(scene===1 && e.gpui_web_action(h,2)<0) throw Error("action");
     for(let j=0;j<8;j++) {
       if(scene===111 && e.gpui_web_wheel(h,24)<0) throw Error("scroll");
       const rc=e.gpui_web_step(h,s.t+=16);
       if(rc<0 || !(rc&1) || e.gpui_web_last_frame_allocs(h)) throw Error("redraw "+rc);
     }
     us[slot]=Math.round((performance.now()-start)*1000);
     if(!us[slot] || e.gpui_web_frame_count(h)-before!==8) throw Error("block");
   }
   check();
   if(i===7 && blocks>8) early=left.gpui_web_fb_hash_lo(states[0].h)>>>0;
   if(i>=0) times.push(us);
 }
 const hash=left.gpui_web_fb_hash_lo(states[0].h)>>>0;
 for(const {e,h} of states) e.gpui_web_destroy(h);
 return {scene,width,nodes,hash,times,early};
}"""


def compare(old, new, pilot=False, patched=False, repeat=False):
    data = dict(height=720, warmup=2, frames=8, runs=[], modules={})
    modules = {}
    for variant, pins in PINS.items():
        if repeat and variant != "scalar":
            continue
        pins = pins[1:] if patched else pins[:2]
        for tag, root, pin in zip("AB", (old, new), pins):
            path = root / f"gpui-c-{variant}.wasm"
            if sha256(path.read_bytes()).hexdigest() != pin:
                raise ValueError(f"Unexpected binary {path}")
            modules[variant, tag] = encoded(path)
            data["modules"][variant + tag] = [pin, path.stat().st_size]
    orders = ORDER[::-1] + ORDER if repeat else ORDER
    cases_to_run = [(1, 1023)] if repeat else CASES
    variants = ["scalar"] if repeat else list(PINS)
    with sync_playwright() as p:
        for index, order in enumerate(orders[:1] if pilot else orders):
            for variant in variants[::(-1 if index % 2 else 1)]:
                browser = p.chromium.launch(executable_path=shutil.which("chromium"))
                data["browser"] = browser.version
                page = browser.new_page()
                cases = []
                for scene, width in cases_to_run[::(-1 if index in (2, 3, 5, 7) else 1)]:
                    for slot, tag in zip(("left", "right"), order):
                        page.evaluate(LOAD, [slot, modules[variant, tag]])
                    cases.append(page.evaluate(RUN, [scene, width, 32 if repeat else 8]))
                browser.close()
                data["runs"].append(dict(variant=variant, order=order, cases=cases))
                print(index, order, variant, file=sys.stderr, flush=True)
    return data


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("old", type=Path)
    parser.add_argument("new", type=Path)
    parser.add_argument("--pilot", action="store_true")
    parser.add_argument("--patched", action="store_true")
    parser.add_argument("--repeat", action="store_true", help="Repeat the patched scalar dashboard at 1023 px")
    args = parser.parse_args()
    print(json.dumps(compare(args.old, args.new, args.pilot, args.patched or args.repeat, args.repeat)))
