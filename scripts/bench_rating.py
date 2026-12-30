"""Compare a saved 55d16f9 ui-kit/scales.js with the working rating control."""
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
BASE_SHA256 = "b961f5fc3b60ad344c79818d10d601ad2c4fc22b4bc9009fc7bfa71ef6d818c8"
WARMUPS, BATCHES, EVENTS = 4, 40, 200

SETUP = """async count => {
  const {mountRating} = await import("./scales.js");
  const host = document.querySelector("main");
  let callbacks = 0, last;
  const rating = mountRating(host, {value:4, onChange:state => { callbacks++; last = state.value; }});
  const {root} = rating;
  const group = root.querySelector('[role="radiogroup"]');
  const output = root.querySelector("output");
  const caption = root.querySelector('[data-gpui-part="caption"]');
  const labels = ["Poor", "Fair", "Good", "Very good", "Excellent"];
  const radios = [...group.querySelectorAll('input[type="radio"]')];
  const ids = [group, ...radios].map(el => el.dataset.gpuiId);
  const path = [1, 2, 3, 5, 4];
  if (radios.length !== 5 || ids.some(id => !id) || new Set(ids).size !== 6 || count % path.length)
    throw Error("Expected five unique choices and complete cycles");
  await document.fonts.ready;
  const state = el => JSON.parse(el.dataset.gpuiState);
  function check(value, expected) {
    if (callbacks !== expected || (expected && last !== value) || state(root).value !== value ||
        state(group).index !== value-1 || group.dataset.gpuiId !== ids[0] ||
        group.dataset.gpuiAction !== "select" || output.value !== value + " / 5" ||
        caption.textContent !== labels[value-1])
      throw Error("Wrong rating, group metadata, caption or callback count");
    for (const [i, radio] of radios.entries()) {
      const selected = i + 1 === value;
      const info = state(radio);
      if (radio.checked !== selected || info.checked !== selected || info.disabled !== false ||
          radio.dataset.gpuiId !== ids[i+1] || radio.dataset.gpuiAction !== "select" ||
          !JSON.parse(radio.dataset.gpuiActions).includes("select") || Number(radio.value) !== i+1 ||
          radio.getAttribute("aria-label") !== (i+1) + " of 5, " + labels[i] ||
          radio.closest("label").classList.contains("gk-filled") !== (i < value))
        throw Error("Wrong radio, star fill or agent state");
    }
  }
  function send(value) {
    const radio = radios[value-1];
    radio.checked = true;
    radio.dispatchEvent(new Event("change", {bubbles:true}));
  }
  check(4,0);
  window.audit = async () => {
    let mutations = 0;
    callbacks = 0;
    const observer = new MutationObserver(records => { mutations += records.length; });
    observer.observe(root, {attributes:true, subtree:true, childList:true, characterData:true});
    for (let i=0; i<count; i++) {
      const value = path[i % path.length];
      if (radios[value-1].checked) throw Error("Selection did not change");
      send(value);
      check(value,i+1);
      await Promise.resolve();
      check(value,i+1);
    }
    observer.disconnect();
    return {change:{events:count, callbacks, mutations, mutations_per_event:mutations/count}};
  };
  window.batch = async () => {
    callbacks = 0;
    const start = performance.now();
    for (let i=0; i<count; i++) {
      send(path[i % path.length]);
      await Promise.resolve();
    }
    const elapsed = performance.now() - start;
    check(4,count);
    return {change:elapsed * 1000 / count};
  };
  window.teardown = () => {
    rating.destroy();
    if (host.childElementCount) throw Error("Retained rating");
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
            raise ValueError("Provide the ui-kit/scales.js file from revision 55d16f9")
        (dest / "scales.js").write_bytes(data)
        (dest / "index.html").write_text(
            '<!doctype html><link rel="stylesheet" href="kit.css"><link rel="stylesheet" href="scales.css">'
            '<main class="gk" style="width:760px"></main>')
        results[version] = dict(sha256=digest, bytes=len(data), samples_us=dict(change=[]))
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
            batch = pages[version].evaluate("() => window.batch()")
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
    parser.add_argument("baseline", type=Path, help="Path to ui-kit/scales.js from 55d16f9")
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
                    "baseline": "55d16f9", "shared_sha256": shared, "warmups": WARMUPS,
                    "batches": BATCHES, "events_per_batch": EVENTS,
                    "scope": "Headless Chromium. Alternate build order each batch. Select ratings "
                             "1, 2, 3, 5, 4 repeatedly, starting at 4. Set radio.checked and dispatch "
                             "a synthetic bubbling change event. Include callbacks and microtask "
                             "checkpoints. Exclude setup, checks and paint. No forced layout. Audit "
                             "each selection before and after microtasks and count subtree mutation "
                             "records separately. Microseconds per event, median and nearest-rank p95 "
                             "of batch means.",
                    "results": results,
                }, separators=(",", ":")))
                browser.close()
            finally:
                server.shutdown()
