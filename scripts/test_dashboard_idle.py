"""Replay idle, wake, interrupted tweens and synchronous writes against the release."""
import shutil
import sys
from pathlib import Path

from bench_gsap_pair import LOAD, encoded, sync_playwright

TRACE = """() => {
  const e=scene, frames=[];
  for(const dark of [0,1]){
    const h=e.gpui_web_create(760,320,1);
    if(!h || !e.gpui_web_gsap_enabled()) throw Error("GSAP mount");
    const prop=(key,value)=>{
      if(e.gpui_web_set_prop_i32(h,key,value)<0) throw Error("prop");
    };
    const select=id=>{
      if(e.gpui_web_select_scene(h,id)<0) throw Error("scene");
      prop(1,dark);
    };
    let t=0;
    function run(action,n){
      if(action && e.gpui_web_action(h,action)<0) throw Error("action");
      for(let j=0;j<n;j++){
        const rc=e.gpui_web_step(h,t+=16);
        if(rc<0 || e.gpui_web_last_frame_allocs(h)) throw Error("step");
        const nodes=Array.from({length:e.gpui_web_a11y_count(h)},(_,i)=>[
          String(e.gpui_web_a11y_id(h,i)),e.gpui_web_a11y_role(h,i),
          e.gpui_web_a11y_flags(h,i),e.gpui_web_a11y_value(h,i),
          ...[0,1,2,3].map(a=>e.gpui_web_a11y_bound(h,i,a))
        ]);
        frames.push([rc,e.gpui_web_fb_hash_lo(h),e.gpui_web_idle_skips(h),
                     e.gpui_web_gsap_active_tweens(h),e.gpui_web_get_prop_f32(h,102),
                     e.gpui_web_get_prop_f32(h,103),nodes]);
      }
    }
    select(1);
    run(0,3);
    if(frames.at(-1)[0]!==0) throw Error("initial idle");
    t+=60000;
    run(2,6);
    if(frames.at(-1)[5]===220 || frames.at(-1)[1]===frames.at(-7)[1]) throw Error("wake");
    run(3,30);
    run(4,36);
    run(5,32);
    run(5,32);
    run(6,24);
    prop(15,1);
    run(2,4);
    run(4,4);
    prop(15,0);
    select(119);
    run(7,8);
    run(8,3);
    run(10,3);
    run(9,5);
    run(11,60);
    run(1,4);
    if(frames.at(-1)[4]!==32 || frames.at(-1)[0]!==0) throw Error("reset");
    e.gpui_web_destroy(h);
  }
  return frames;
}"""


def check(before, after):
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        page = browser.new_page()
        for target in ("scalar", "simd128"):
            traces = []
            for folder in (before, after):
                page.evaluate(LOAD, ["scene", encoded(folder / f"gpui-c-{target}.wasm")])
                traces.append(page.evaluate(TRACE))
            for i, (a, b) in enumerate(zip(*traces, strict=True)):
                if a != b:
                    raise ValueError(f"{target} frame {i} mismatch: {a[:6]} vs {b[:6]}")
            print(target, len(traces[0]), "frames match")
        browser.close()


if __name__ == "__main__":
    check(*map(Path, sys.argv[1:]))
