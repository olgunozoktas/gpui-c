"""Measure scene 1 startup through the first requested frame and teardown."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import sys

from bench_gsap_pair import LOAD, SNAPSHOT, encoded, sync_playwright

RUN = """([order, pair, expected]) => {
  const resident={}, rows=[];
  function mount(e, direct) {
    const h=direct ? e.gpui_web_create_scene(760,320,1,1) : e.gpui_web_create(760,320,1);
    if (!h || (!direct && e.gpui_web_select_scene(h,1)!==0) || e.gpui_web_step(h,16)!==1)
      throw Error("mount");
    return h;
  }
  function verify(e, h, direct) {
    if (e.gpui_web_fb_hash_lo(h)!==expected || e.gpui_web_last_frame_allocs(h) ||
        (direct && e.gpui_web_frame_count(h)!==1)) throw Error("frame");
  }
  for (const k of order) {
    const e=globalThis["slot"+k], direct=pair[k]==='b';
    if (direct !== !!e.gpui_web_create_scene) throw Error("release");
    resident[k]=mount(e,direct);
    const h=mount(e,direct);
    verify(e,h,direct);
    e.gpui_web_destroy(h);
  }
  for(let i=-4;i<24;i++){
    const row=[];
    for(const k of (i%2 ? [...order].reverse() : order)){
      const e=globalThis["slot"+k], direct=pair[k]==='b', t=performance.now();
      for(let j=0;j<8;j++) e.gpui_web_destroy(mount(e,direct));
      row[k]=Math.round((performance.now()-t)*1000);
    }
    if(i>=0) rows.push(row);
  }
  for(const k of order){
    const e=globalThis["slot"+k], direct=pair[k]==='b', h=mount(e,direct);
    verify(e,h,direct);
    verify(e,resident[k],direct);
    e.gpui_web_destroy(h);
    e.gpui_web_destroy(resident[k]);
  }
  return rows;
}"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("a", type=Path)
    parser.add_argument("b", type=Path)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    ref = json.loads((Path(__file__).resolve().parents[1] / "reports/benchmarks/gsap-cache.json").read_text())["snapshot"]
    data = dict(size=[760, 320], warmup=4, cycles=8, blocks=24, frame=ref[0][1], targets={})
    with sync_playwright() as pw:
        for target in ("scalar", "simd128"):
            modules = {}
            result = data["targets"][target] = dict(modules={}, ab=[], aa=[], bb=[])
            for k, folder in vars(args).items():
                if k == "out":
                    continue
                path = folder / f"gpui-c-{target}.wasm"
                digest = hashlib.sha256(path.read_bytes()).hexdigest()
                if json.loads((folder / "manifest.json").read_text())["files"][path.name]["sha256"] != digest:
                    raise ValueError("Module mismatch")
                result["modules"][k] = dict(sha256=digest, bytes=path.stat().st_size)
                modules[k] = encoded(path)
            for i in range(6):
                order = [1, 0] if i % 2 else [0, 1]
                # Each comparison takes each position twice.
                sequence = ("ab", "aa", "bb")
                for pair in sequence[i % 3:] + sequence[:i % 3]:
                    browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
                    if data.setdefault("browser", browser.version) != browser.version:
                        raise ValueError("Browser changed")
                    page = browser.new_page()
                    for k in order:
                        page.evaluate(LOAD, ["slot"+str(k), modules[pair[k]]])
                        if page.evaluate(SNAPSHOT, "slot"+str(k)) != ref:
                            raise ValueError("Reference mismatch")
                    rows = page.evaluate(RUN, [order, pair, data["frame"]])
                    result[pair].append(dict(order=order, block_us=rows))
                    browser.close()
                print(target, i+1, file=sys.stderr, flush=True)
    args.out.write_text(json.dumps(data, separators=(",", ":")) + "\n")


if __name__ == "__main__":
    main()
