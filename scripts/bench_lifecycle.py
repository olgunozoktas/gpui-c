"""Compare archived dashboard lifecycles with and without stage probes."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import shutil
import sys
import time

from bench_gsap_arena import LOAD, SNAPSHOT, encoded, sync_playwright

ROOT = Path(__file__).resolve().parents[1]
MEASURE = """([order, split, expected]) => {
  const now = () => performance.now();
  let quantum = Infinity, prev = now();
  for (let i=0; i<16; i++) {
    let t; do { t=now(); } while(t===prev);
    quantum = Math.min(quantum, t-prev);
    prev=t;
  }
  function mount(e) {
    const h=e.gpui_web_create(760,320,1);
    if (!h || e.gpui_web_select_scene(h,1)!==0 || e.gpui_web_step(h,16)!==1)
      throw Error("mount");
    return h;
  }
  function verify(e,h) {
    if (e.gpui_web_fb_hash_lo(h)!==expected || e.gpui_web_last_frame_allocs(h))
      throw Error("unexpected frame or allocation");
  }
  const resident={}, rows=[];
  for (const arm of order) {
    const e=globalThis[arm];
    resident[arm]=mount(e);
    const test=mount(e);
    verify(e,test);
    e.gpui_web_destroy(test);
  }
  for (let i=-4; i<24; i++) {
    const row={};
    for (const arm of (i%2 ? [...order].reverse() : order)) {
      const e=globalThis[arm], label=i+arm;
      const phases=[0,0,0];
      if (split && i>=0) performance.mark(label+"start");
      const begin=now();
      if (!split) {
        for (let j=0;j<8;j++) e.gpui_web_destroy(mount(e));
      } else {
        for (let j=0;j<8;j++) {
          const start=now(), h=e.gpui_web_create(760,320,1), created=now();
          if (!h || e.gpui_web_select_scene(h,1)!==0 || e.gpui_web_step(h,16)!==1)
            throw Error("split mount");
          const drawn=now();
          e.gpui_web_destroy(h);
          const end=now();
          phases[0]+=created-start;
          phases[1]+=drawn-created;
          phases[2]+=end-drawn;
        }
      }
      const elapsed=now()-begin;
      if (split && i>=0) performance.mark(label+"end");
      row[arm]=[elapsed,...(split ? phases : [])].map(v=>Math.round(v*1000));
    }
    if (i>=0) rows.push(row);
  }
  for (const arm of order) {
    const e=globalThis[arm], h=mount(e);
    verify(e,h);
    e.gpui_web_destroy(h);
    verify(e,resident[arm]);
    e.gpui_web_destroy(resident[arm]);
  }
  return {order,quantum_us:Math.round(quantum*1000),rows};
}"""


def measure(page, order, split, expected):
    if not split:
        return page.evaluate(MEASURE, [order, False, expected])
    cdp = page.context.new_cdp_session(page)
    events, done = [], []
    cdp.on("Tracing.dataCollected", lambda event: events.extend(event["value"]))
    cdp.on("Tracing.tracingComplete", lambda event: done.append(event))
    cdp.send("Tracing.start", {"categories": "-*,blink.user_timing", "transferMode": "ReportEvents"})
    trial = page.evaluate(MEASURE, [order, True, expected])
    cdp.send("Tracing.end")
    deadline = time.monotonic() + 10
    while not done and time.monotonic() < deadline:
        page.wait_for_timeout(20)
    if not done or done[0].get("dataLossOccurred"):
        raise RuntimeError("Incomplete trace")
    marks = {e["name"]: e for e in events}
    for i, row in enumerate(trial["rows"]):
        for arm in order:
            a, b = (marks[f"{i}{arm}{key}"] for key in ("start", "end"))
            if (a["pid"], a["tid"]) != (b["pid"], b["tid"]):
                raise RuntimeError("Mismatched trace threads")
            row[arm].extend(b[key] - a[key] for key in ("ts", "tts"))
    return trial


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("old", type=Path)
    cli.add_argument("new", type=Path)
    cli.add_argument("output", type=Path)
    args = cli.parse_args()
    base = ROOT / "reports/benchmarks"
    ref = json.loads((base / "gsap-cache.json").read_text())["snapshot"]
    expected = json.loads((base / "opt18-isolated.json").read_text())
    report = dict(frame=ref[0][1], size=[760, 320], warmup=4, blocks=24, cycles=8,
                  columns_us=["total", "create", "select_step", "destroy", "trace_wall", "trace_thread"],
                  targets={})
    with sync_playwright() as pw:
        for target in ("simd128", "scalar"):
            hashes = expected[target]["modules"]
            modules = {}
            for k, folder in zip("ab", (args.old, args.new)):
                path = folder / f"gpui-c-{target}.wasm"
                if sha256(path.read_bytes()).hexdigest() != hashes[k]:
                    raise ValueError("Archived module mismatch")
                modules[k] = encoded(path)
            trials = report["targets"][target] = {"modules": hashes, "plain": {}, "split": {}}
            for i in range(4):
                order = "ba" if i % 2 else "ab"
                for pair in (("ab", "aa", "bb") if i % 2 == 0 else ("bb", "aa", "ab")):
                    for mode in (("plain", "split") if i < 2 else ("split", "plain")):
                        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
                        if report.setdefault("browser", browser.version) != browser.version:
                            raise ValueError("Browser changed")
                        page = browser.new_page()
                        for arm in order:
                            page.evaluate(LOAD, [arm, modules[pair["ab".index(arm)]]])
                            if page.evaluate(SNAPSHOT, arm) != ref:
                                raise ValueError("Reference trace mismatch")
                        trial = measure(page, order, mode == "split", report["frame"])
                        trials[mode].setdefault(pair, []).append(trial)
                        browser.close()
                print(target, i+1, file=sys.stderr, flush=True)
    args.output.write_text(json.dumps(report, separators=(",", ":")) + "\n")


if __name__ == "__main__":
    main()
