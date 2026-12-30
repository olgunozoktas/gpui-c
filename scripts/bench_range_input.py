"""Compare a saved 990462d ui-kit/scales.js with the working range slider."""
import argparse
from functools import partial
import hashlib
from http.server import ThreadingHTTPServer
import json
import math
from pathlib import Path
import platform
import shutil
import statistics
import tempfile
import threading

from playwright.sync_api import sync_playwright

from bench_gallery_fields import IsolatedHandler, VIEWPORT


ROOT = Path(__file__).resolve().parents[1]
BASE_SHA256 = "39ceab0f909cfb5a1a90f3f3f4a92693eb1d39ca5b13f1940de7ade9a5337f25"
WARMUPS, BATCHES, EVENTS = 4, 40, 200

SETUP = """async count => {
  const {mountRangeSlider} = await import("./scales.js");
  const host = document.querySelector("main");
  let callbacks = 0, last;
  const slider = mountRangeSlider(host, {onChange:state => { callbacks++; last = state; }});
  const {root} = slider;
  const low = root.querySelector('input[data-gpui-part="lower"]');
  const high = root.querySelector('input[data-gpui-part="upper"]');
  const output = root.querySelector("output");
  const state = el => JSON.parse(el.dataset.gpuiState);
  const ids = [low.dataset.gpuiId, high.dataset.gpuiId];
  await document.fonts.ready;
  function check(lower, upper, expected) {
    const correct = s => s.min === 0 && s.max === 100 && s.lower === lower && s.upper === upper;
    if (!correct(state(root)) || callbacks !== expected || (expected && !correct(last)) ||
        output.value !== lower + " – " + upper ||
        low.getAttribute("aria-valuemax") !== String(upper) ||
        high.getAttribute("aria-valuemin") !== String(lower))
      throw Error("Unexpected range, bounds, output or callback count");
    for (const [el, value, id] of [[low,lower,ids[0]],[high,upper,ids[1]]]) {
      if (!id || ids[0] === ids[1] || el.dataset.gpuiId !== id || el.dataset.gpuiAction !== "set" ||
          el.type !== "range" || el.valueAsNumber !== value || state(el).value !== value ||
          state(el).disabled !== false)
        throw Error("Unexpected thumb identity or metadata");
    }
  }
  const paths = {
    same:[[low,25,75],[high,25,75],[low,25,75],[high,25,75]],
    change:[[low,26,75],[high,26,74],[low,25,74],[high,25,75]]
  };
  function send(el, lower, upper) {
    el.valueAsNumber = el === low ? lower : upper;
    el.dispatchEvent(new Event("input", {bubbles:true}));
  }
  check(25,75,0);
  window.audit = async () => {
    const results = {};
    for (const [name, path] of Object.entries(paths)) {
      let mutations = 0;
      callbacks = 0;
      const observer = new MutationObserver(records => { mutations += records.length; });
      observer.observe(root, {attributes:true, subtree:true, childList:true, characterData:true});
      for (let i=0; i<count; i++) {
        const [el, lower, upper] = path[i % path.length];
        send(el,lower,upper);
        const expected = name === "change" ? i + 1 : 0;
        check(lower,upper,expected);
        await Promise.resolve();
        check(lower,upper,expected);
      }
      observer.disconnect();
      results[name] = {events:count, callbacks, mutations, mutations_per_event:mutations/count};
    }
    return results;
  };
  window.batch = async reverse => {
    const result = {};
    const order = Object.keys(paths);
    if (reverse) order.reverse();
    for (const name of order) {
      const path = paths[name];
      callbacks = 0;
      const start = performance.now();
      for (let i=0; i<count; i++) {
        const [el, lower, upper] = path[i % path.length];
        send(el,lower,upper);
        await Promise.resolve();
      }
      result[name] = (performance.now() - start) * 1000 / count;
      check(25,75,name === "change" ? count : 0);
    }
    return result;
  };
  window.teardown = () => {
    slider.destroy();
    if (host.childElementCount) throw Error("Retained range slider");
  };
}"""


def prepare(directory, baseline):
    versions = {"before": baseline, "after": ROOT / "ui-kit/scales.js"}
    results = {}
    for version, path in versions.items():
        dest = directory / version
        dest.mkdir()
        data = path.read_bytes()
        digest = hashlib.sha256(data).hexdigest()
        if version == "before" and digest != BASE_SHA256:
            raise ValueError("Provide the ui-kit/scales.js file from revision 990462d")
        (dest / "scales.js").write_bytes(data)
        (dest / "index.html").write_text(
            '<!doctype html><link rel="stylesheet" href="kit.css"><link rel="stylesheet" href="scales.css">'
            '<main class="gk" style="width:760px"></main>')
        results[version] = dict(sha256=digest, bytes=len(data), samples_us=dict(same=[], change=[]))
    dependencies = results["after"]["dependencies"] = {}
    for name in ("rating.js", "range-slider.js", "scale-base.js"):
        data = (ROOT / "ui-kit" / name).read_bytes()
        (directory / "after" / name).write_bytes(data)
        dependencies[name] = hashlib.sha256(data).hexdigest()
    shared = {}
    for name in ("agent.js", "kit.css", "scales.css"):
        data = (ROOT / "ui-kit" / name).read_bytes()
        shared[name] = hashlib.sha256(data).hexdigest()
        for version in versions:
            (directory / version / name).write_bytes(data)
    return results, shared


def compare(browser, port, results):
    pages, errors = {}, []
    for version in results:
        page = pages[version] = browser.new_page(viewport=VIEWPORT)
        page.on("pageerror", lambda error: errors.append(str(error)))
        page.goto(f"http://127.0.0.1:{port}/{version}/")
        page.evaluate(SETUP, EVENTS)
    for i in range(-WARMUPS, BATCHES):
        for version in reversed(pages) if i % 2 else pages:
            batch = pages[version].evaluate("reverse => window.batch(reverse)", bool((i // 2) % 2))
            if i >= 0:
                for name, elapsed in batch.items():
                    results[version]["samples_us"][name].append(round(elapsed, 4))
    for version, page in pages.items():
        results[version]["audit"] = page.evaluate("() => window.audit()")
        page.evaluate("() => window.teardown()")
        results[version]["summary_us"] = {
            name: dict(median=statistics.median(values), p95=sorted(values)[math.ceil(.95 * len(values)) - 1])
            for name, values in results[version]["samples_us"].items()
        }
    if errors:
        raise RuntimeError(errors)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", nargs="?", type=Path, default=ROOT / "_site/ui-kit/scales.js")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp, sync_playwright() as pw:
        results, shared = prepare(Path(tmp), args.baseline)
        handler = partial(IsolatedHandler, directory=tmp)
        with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server:
            threading.Thread(target=server.serve_forever, daemon=True).start()
            try:
                browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
                compare(browser, server.server_port, results)
                print(json.dumps({
                    "platform": platform.platform(), "chromium": browser.version, "viewport": VIEWPORT,
                    "baseline": "990462d", "shared_sha256": shared, "warmups": WARMUPS,
                    "batches": BATCHES, "events_per_batch": EVENTS,
                    "scope": "Headless Chromium. Alternate build order each batch and case order every two. "
                             "Assign native range values and dispatch synthetic bubbling input events, "
                             "alternating thumbs at 25 and 75 or moving both inward one unit and back. "
                             "Include callbacks and microtask checkpoints. Exclude setup, checks and paint. "
                             "No forced layout. Separate audit checks metadata before and after microtasks "
                             "and counts subtree mutation records. Microseconds per event, median and "
                             "nearest-rank p95 of batch means.",
                    "results": results,
                }, separators=(",", ":")))
                browser.close()
            finally:
                server.shutdown()
