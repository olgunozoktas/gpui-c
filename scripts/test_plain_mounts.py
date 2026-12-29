"""Compare archived and current GSAP-disabled app outputs under the shipping cap."""
import json
from pathlib import Path
import shutil
import sys
from bench_gsap_arena import LOAD, MEMORY, TARGETS, encoded, inspect_wasm, sync_playwright

TRACE = """() => {
  const e = scene, h = e.gpui_web_create(760,320,1), frames = [];
  if (!h || e.gpui_web_gsap_enabled) throw Error("Expected plain build");
  let t = 0;
  for (const s of [1,102,106,107]) {
    if (e.gpui_web_select_scene(h,s)<0) throw Error("select");
    for (let i=0; i<12; ++i) {
      const rc = e.gpui_web_step(h,t+=16);
      if (rc<0) throw Error("step");
      const ids = Array.from({length:e.gpui_web_a11y_count(h)},(_,j)=>String(e.gpui_web_a11y_id(h,j)));
      frames.push([rc,e.gpui_web_fb_hash_lo(h),ids]);
      if (i===1 && s===1 && e.gpui_web_action(h,2)<0) throw Error("toggle");
      if (i===1 && s!==1) {
        const id = BigInt(ids.at(-1));
        if (e.gpui_web_focus(h,s,id)<0 || e.gpui_web_activate(h,s,id)<0) throw Error("control");
      }
    }
  }
  if (frames[1][1]===frames[6][1]) throw Error("static dashboard");
  e.gpui_web_destroy(h);
  return frames;
}"""


def compare(before, after):
    data = {}
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        page = browser.new_page()
        for version, folder in (("before", before), ("after", after)):
            for target in TARGETS:
                module = folder / f"gpui-c-{target}.wasm"
                info = inspect_wasm(module)
                if info["memories"][0]["max_pages"] != 4096:
                    raise ValueError("Expected 256 MiB maximum")
                page.evaluate(LOAD, ["scene", encoded(module)])
                trace = page.evaluate(TRACE)
                if trace != data.setdefault("trace", trace):
                    raise ValueError("Plain output changed")
                page.evaluate(LOAD, ["scene", encoded(module)])
                # Record first mount and remount separately. A failed high-water allocation
                # can leave too little contiguous space for the final remount.
                memory = page.evaluate(MEMORY, [8, int(target == "simd128"), trace[0][1], False])
                if version == "after":
                    baseline = data["before"][target]["memory"]
                    if any(len(memory[k]) < len(baseline[k]) for k in ("mounted", "reused")):
                        raise ValueError("Plain capacity regression")
                data.setdefault(version, {})[target] = dict(sha256=info["sha256"], memory=memory)
        browser.close()
    return data


if __name__ == "__main__":
    print(json.dumps(compare(Path(sys.argv[1]), Path(sys.argv[2]))))
