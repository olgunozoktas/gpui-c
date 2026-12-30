"""Measure synchronous table updates and DOM churn in an isolated local Chromium tab."""
import argparse
from hashlib import sha256
from http.server import ThreadingHTTPServer
import json
from pathlib import Path
import shutil
import threading

from playwright.sync_api import sync_playwright
from serve_static import make_handler

PROBE = """profileJump => {
  const {instance:api, runtime} = window.__gpuiDocs;
  const canvas = api.canvas, ex = api.ex;
  const step = offset => {
    api.setPropF32(23,offset);
    const rc = api.stepNow(performance.now());
    if (rc < 0 || !(rc & 1)) throw Error("missing frame");
  };
  const cells = () => canvas.querySelectorAll('[role=cell]').length;
  const result = {variant:runtime.meta.variant, memory:ex.memory.buffer.byteLength,
    width:canvas.width, height:canvas.height, cells:cells(), samples:{}};
  const observer = new MutationObserver(()=>{});
  const patterns = [["pixel",1],["row",24],["jump",7919*24]];
  for (const [key,stride] of patterns) {
    for (let i=1;i<=8;i++) step(i*stride % 2399000);

    const times = [];
    for (let block=0; block<12; ++block) {
      const start = performance.now();
      for (let j=0; j<8; j++) step(((block*8+j+9)*stride) % 2399000);
      times.push(Math.round(1000*(performance.now()-start)/8));
    }
    result.samples[key] = {times,hash:ex.gpui_web_fb_hash_lo(api.handle)>>>0};
  }
  // Count WASM reads and DOM edits separately from elapsed time.
  let idReads = 0;
  api.ex = {...ex, gpui_web_a11y_id(handle, i) {
    ++idReads;
    return ex.gpui_web_a11y_id(handle, i);
  }};
  for (const [key,stride] of patterns) {
    for (let i=1;i<=8;i++) step(i*stride % 2399000);
    idReads = 0;
    observer.observe(canvas, {childList:true,subtree:true,characterData:true,attributes:true});
    let mutations=0, added=0, removed=0, textWrites=0, attributes=0;
    for (let i=9;i<=104;i++) {
      step(i*stride % 2399000);
      for (const record of observer.takeRecords()) {
        if (record.type === "attributes") ++attributes;
        else if (record.type === "characterData") ++textWrites;
        else {
          ++mutations;
          added += record.addedNodes.length;
          removed += record.removedNodes.length;
        }
      }
    }
    observer.disconnect();
    if (result.samples[key].hash !== (ex.gpui_web_fb_hash_lo(api.handle)>>>0))
      throw Error("replay mismatch");
    Object.assign(result.samples[key], {mutations,added,removed,textWrites,attributes,idReads});
  }
  api.ex = ex;
  if (profileJump) {
    // Interleave phases in the real stepNow order. Sum unrounded intervals
    // (including zero clock ticks) across a complete jump trace per batch.
    const stride = patterns.find(([key]) => key === "jump")[1];
    const jump = i => step(i*stride % 2399000);
    const profile = result.jumpProfile = {framesPerBatch:96, hash:result.samples.jump.hash,
      setter:[], wasm:[], present:[], a11y:[], onFrame:[], other:[], total:[]};
    const expectedDOM = canvas.innerHTML;
    const original = {setPropF32:api.setPropF32, _present:api._present,
      _syncA11y:api._syncA11y, onFrame:api.onFrame};
    let elapsed;
    const timed = (key, fn) => function(...args) {
      const start = performance.now();
      const value = fn.apply(this, args);
      elapsed[key] += performance.now() - start;
      return value;
    };
    try {
      api.setPropF32 = timed("setter", original.setPropF32);
      api.ex = {...ex, gpui_web_step:timed("wasm", ex.gpui_web_step)};
      api._present = timed("present", original._present);
      api._syncA11y = timed("a11y", original._syncA11y);
      if (original.onFrame) api.onFrame = timed("onFrame", original.onFrame);
      for (let batch=0; batch<8; ++batch) {
        elapsed = {setter:0, wasm:0, present:0, a11y:0, onFrame:0};
        for (let i=1; i<=8; ++i) jump(i);
        for (const key of Object.keys(elapsed)) elapsed[key] = 0;
        const start = performance.now();
        for (let i=9; i<9+profile.framesPerBatch; ++i) jump(i);
        const total = performance.now() - start;
        if ((ex.gpui_web_fb_hash_lo(api.handle)>>>0) !== profile.hash ||
            canvas.innerHTML !== expectedDOM) throw Error("jump profile replay mismatch");
        // Integer microseconds per batch. Other includes dispatch, callback
        // argument construction, the loop and instrumentation overhead.
        let other = Math.round(1000*total);
        profile.total.push(other);
        for (const [key, ms] of Object.entries(elapsed)) {
          const us = Math.round(1000*ms);
          profile[key].push(us);
          other -= us;
        }
        profile.other.push(other);
      }
    } finally {
      api.ex = ex;
      Object.assign(api, original);
    }
  }
  return result;
}"""


def sample(browser, site, target, profile_jump=False):
    class Handler(make_handler(str(site), "/gpui-c/")):
        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        page = browser.new_page(viewport={"width":1360,"height":900})
        page.goto(f"http://127.0.0.1:{server.server_port}/gpui-c/showcase/?variant={target}#scene=table")
        page.wait_for_function("()=>window.__gpuiDocs?.instance?.sceneId === 3")
        row = page.evaluate(PROBE, profile_jump)
        assert (row["width"],row["height"]) == (800,500)
        page.close()
        server.shutdown()
    return row


def measure(before, after, profile_jump=False):
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        result = dict(chromium=browser.version)
        hashes = None
        for key, site in (("before",before),("after",after)):
            result[key] = dict(files={f.name:sha256(f.read_bytes()).hexdigest()
                               for f in (site/"wasm").glob("gpui-c*")}, runs=[])
        for target in ("scalar","auto"):
            for i in range(4):
                builds = [("before",before),("after",after)]
                for key, site in (reversed(builds) if i % 2 else builds):
                    row = sample(browser,site,target,profile_jump)
                    assert row["variant"] == ("scalar" if target=="scalar" else "simd128")
                    actual = [r["hash"] for r in row["samples"].values()]
                    if hashes is None:
                        hashes = actual
                    assert hashes == actual
                    result[key]["runs"].append(row)
        browser.close()
        return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument("--profile-jump", action="store_true",
                        help="add separate phase timings in microseconds per 96-frame jump batch")
    print(json.dumps(measure(**vars(parser.parse_args())),indent=2))
