"""Compare isolated GPUI-C adapter builds. See BENCHMARKS.md for preparation."""
import base64
import ctypes
import json
import math
import shutil
import sys
import time
from pathlib import Path
from playwright.sync_api import sync_playwright

CASES = {"idle": (0, 400000), "sparse": (8, 8192), "dense": (512, 256),
         "cancel_mount_destroy": (-1, 16)}
WARM = 4
SAMPLES = 12
ROUNDS = 6


def encoded(path):
    return base64.b64encode(path.read_bytes()).decode()


def native(lib, count, batch):
    peak = lib.mount_host(count)
    if peak <= 0:
        raise ValueError(peak)
    if count < 0 and lib.finish_host() != 0:
        raise ValueError("cancel")
    run = lib.lifecycle if count < 0 else lib.advance_frames
    samples = []
    for i in range(WARM + SAMPLES):
        start = time.perf_counter_ns()
        status = run(batch)
        elapsed = time.perf_counter_ns() - start
        if status:
            raise ValueError(status)
        if i >= WARM:
            samples.append(elapsed / batch)
    return [peak, lib.finish_host() if count >= 0 else 0, samples]


LOAD = """async ([id,bytes]) => {
  const {instance} = await WebAssembly.instantiate(Uint8Array.from(atob(bytes), c=>c.charCodeAt(0)),
      {env:{now_ms:()=>0}});
  globalThis[id] = instance.exports;
}"""
SNAPSHOT = """id => {
  const e=globalThis[id], h=e.gpui_web_create(760,320,1), frames=[];
  if (!h || !e.gpui_web_gsap_enabled()) throw Error("mount");
  let t=0;
  for (const s of [1,102,106,107]) {
    if (e.gpui_web_select_scene(h,s)<0) throw Error("scene");
    for (let i=0;i<12;i++){
      const status=e.gpui_web_step(h,t+=16);
      if(status<0) throw Error("step");
      const nodes=Array.from({length:e.gpui_web_a11y_count(h)},(_,j)=>[
        String(e.gpui_web_a11y_id(h,j)),e.gpui_web_a11y_role(h,j),e.gpui_web_a11y_flags(h,j),
        e.gpui_web_a11y_value(h,j),...[0,1,2,3].map(k=>e.gpui_web_a11y_bound(h,j,k))]);
      const hash=e.gpui_web_fb_hash_lo(h), active=e.gpui_web_gsap_active_tweens(h);
      frames.push([status,hash,nodes,active]);
      if(s===1 && i===1 && e.gpui_web_action(h,2)<0) throw Error("toggle");
      if(s===1 && i===6 && (!active || hash===frames[1][1])) throw Error("static dashboard");
      if(s!==1 && i===1){
        const target=BigInt(nodes.at(-1)[0]);
        if(e.gpui_web_focus(h,s,target)<0 || e.gpui_web_activate(h,s,target)<0)
          throw Error("interaction "+s);
      }
    }
  }
  e.gpui_web_destroy(h);
  return frames;
}"""
MEASURE = """([id,count,batch,warm,n])=>{
  const e=globalThis[id], peak=e.mount_host(count), samples=[];
  if(peak<=0 || (count<0 && e.finish_host()!==0)) throw Error("setup "+peak);
  const run=count<0 ? e.lifecycle : e.advance_frames;
  for(let i=0;i<warm+n;i++){
    const start=performance.now(), rc=run(batch), elapsed=performance.now()-start;
    if(rc) throw Error("run "+rc);
    if(i>=warm) samples.push(elapsed*1e6/batch);
  }
  return [peak,count>=0 ? e.finish_host() : 0,samples];
}"""


def main(root):
    versions = ["old", "new"]
    data = dict(cases=CASES, warmup=WARM, rounds=ROUNDS, samples=SAMPLES, results={})
    libs = {}
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        data["chromium"] = browser.version
        page = browser.new_page()
        snapshot = None
        for v in versions:
            libs[v] = ctypes.CDLL(str(root / v / "native.so"))
            libs[v].finish_host.restype = ctypes.c_double
            for target in ["scalar", "simd128"]:
                module = root / v / "build" / f"web-{target}-gsap" / f"gpui-c-{target}.wasm"
                page.evaluate(LOAD, ["scene", encoded(module)])
                data.setdefault("module_bytes", {}).setdefault(target, {})[v] = module.stat().st_size
                frames = page.evaluate(SNAPSHOT, "scene")
                if snapshot is not None and frames != snapshot:
                    raise ValueError(f"output mismatch {v} {target}")
                snapshot = frames
                page.evaluate(LOAD, [v + target, encoded(root / v / f"{target}.wasm")])
        data["snapshot"] = snapshot
        for target in ["native", "scalar", "simd128"]:
            results = data["results"][target] = {}
            for case, (count, batch) in CASES.items():
                rows = results[case] = {v: [] for v in versions}
                for i in range(ROUNDS):
                    for v in versions[::1 if i % 2 == 0 else -1]:
                        row = (native(libs[v], count, batch) if target == "native" else
                               page.evaluate(MEASURE, [v + target, count, batch, WARM, SAMPLES]))
                        if row[1] < 0 or not all(math.isfinite(x) and x > 0 for x in row[2]):
                            raise ValueError((case, row))
                        rows[v].append(row)
                    if rows["old"][-1][1] != rows["new"][-1][1]:
                        raise ValueError("property checksum")
        browser.close()
    print(json.dumps(data, allow_nan=False))


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve())
