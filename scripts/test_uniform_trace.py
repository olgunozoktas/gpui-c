"""Compare rendered list output and agent geometry with a reference distribution."""
from pathlib import Path
import shutil
import sys

from bench_gsap_pair import LOAD, encoded, sync_playwright

TRACE = """() => {
  const e = scene, h = e.gpui_web_create(760,320,1), frames = [];
  if (!h || e.gpui_web_select_scene(h,110)<0) throw Error("mount");
  const paint = () => {
    if (e.gpui_web_step(h,16*(1+frames.length))<0) throw Error("step");
    const nodes = Array.from({length:e.gpui_web_a11y_count(h)}, (_,i)=>[
      String(e.gpui_web_a11y_id(h,i)),String(e.gpui_web_a11y_parent_id(h,i)),
      e.gpui_web_a11y_role(h,i),e.gpui_web_a11y_flags(h,i),e.gpui_web_a11y_value(h,i),
      ...[0,1,2,3].map(axis=>e.gpui_web_a11y_bound(h,i,axis))
    ]);
    if (nodes.length<2 || !nodes.some(n=>n[0]==="11001")) throw Error("missing list");
    frames.push([e.gpui_web_fb_hash_lo(h),nodes]);
  };
  paint();
  for (const width of [390,760]) {
    if (e.gpui_web_resize(h,width,320,1)<0) throw Error("resize");
    paint();
    for (const row of [0,1,500000,999980,999999]) {
      for (const [mode,arg] of [[1,row],[0,23.5],[0,0.5],[0,-0.25]]) {
        if (e.gpui_web_list_scroll(h,11001n,mode,arg)!==0) throw Error("scroll");
        paint();
      }
    }
  }
  e.gpui_web_destroy(h);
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
            if traces[0] != traces[1] or len({f[0] for f in traces[0]}) < 5:
                raise ValueError(f"{target} list changed or static")
            print(target, len(traces[0]), "frames match")
        browser.close()


if __name__ == "__main__":
    check(*map(Path, sys.argv[1:]))
