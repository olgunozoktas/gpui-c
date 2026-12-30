"""Measure presented table updates and DOM churn in an isolated local Chromium tab."""
import argparse
from hashlib import sha256
from http.server import ThreadingHTTPServer
import json
from pathlib import Path
import shutil
import threading

from playwright.sync_api import sync_playwright
from serve_static import make_handler

PROBE = """() => {
  const {instance:api, runtime} = window.__gpuiDocs;
  const canvas = api.canvas, ex = api.ex;
  const step = offset => {
    api.setPropF32(23,offset);
    if (!(api.stepNow(performance.now()) & 1)) throw Error("missing frame");
  };
  const cells = () => canvas.querySelectorAll('[role=cell]').length;
  const result = {variant:runtime.meta.variant, memory:ex.memory.buffer.byteLength,
    width:canvas.width, height:canvas.height, cells:cells(), samples:{}};
  const observer = new MutationObserver(()=>{});
  observer.observe(canvas, {childList:true,subtree:true});
  for (const [key,stride] of [["pixel",1],["row",24],["jump",7919*24]]) {
    for (let i=1;i<=8;i++) step(i*stride % 2399000);
    observer.takeRecords();
    const times = [];
    for (let block=0; block<12; ++block) {
      const start = performance.now();
      for (let j=0; j<8; j++) step(((block*8+j+9)*stride) % 2399000);
      times.push(Math.round(1000*(performance.now()-start)/8));
    }
    const mutations = observer.takeRecords().length;
    result.samples[key] = {times,mutations,hash:ex.gpui_web_fb_hash_lo(api.handle)>>>0};
  }
  observer.disconnect();
  return result;
}"""


def sample(browser, site, target):
    class Handler(make_handler(str(site), "/gpui-c/")):
        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        page = browser.new_page(viewport={"width":1360,"height":900})
        page.goto(f"http://127.0.0.1:{server.server_port}/gpui-c/showcase/?variant={target}#scene=table")
        page.wait_for_function("()=>window.__gpuiDocs?.instance?.sceneId === 3")
        row = page.evaluate(PROBE)
        assert (row["width"],row["height"]) == (800,500)
        page.close()
        server.shutdown()
    return row


def measure(before, after):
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
                    row = sample(browser,site,target)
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
    print(json.dumps(measure(**vars(parser.parse_args())),indent=2))
