"""Compare warm keyboard navigation within February 2024."""
from functools import partial
import hashlib
from http.server import ThreadingHTTPServer
import json
import math
from pathlib import Path
import platform
import shutil
import statistics
import subprocess
import tempfile
import threading

from playwright.sync_api import sync_playwright

from bench_tasks import Handler, KIT, VIEWPORT


BASE = "5c12d16"
WORKLOAD = dict(sessions=4, warmups=4, samples=20, keys_per_batch=40)

SETUP = """async ({keys_per_batch}) => {
  const {mountDateRangePicker} = await import("./period.js");
  const {root} = mountDateRangePicker(document.querySelector("main"), {month:"2024-02"});
  await document.fonts.ready;
  const days = [...root.querySelectorAll("button[data-date]")];
  if (days.length !== 29) throw Error("Expected leap February");
  const path = [["ArrowRight",2], ["ArrowDown",9], ["ArrowLeft",8], ["ArrowUp",1]];
  const steps = Array.from({length:keys_per_batch}, (_,i) => path[i % path.length]);
  function check(day) {
    const date = "2024-02-" + String(day).padStart(2,"0");
    const target = document.activeElement;
    if (target !== days[day-1] || target.dataset.date !== date ||
        days.some(el => el.tabIndex !== (el === target ? 0 : -1)))
      throw Error("Unexpected focus or day tab stop for " + date);
  }
  function press(key) {
    document.activeElement.dispatchEvent(new KeyboardEvent("keydown", {
      key, bubbles:true, cancelable:true
    }));
    void root.offsetHeight;
  }
  days[0].focus();
  check(1);
  window.batch = () => {
    check(1);
    const start = performance.now();
    for (const [key] of steps) press(key);
    const elapsed = performance.now() - start;
    check(1);
    return +(elapsed / keys_per_batch).toFixed(6);
  };
  // Keep MutationObserver bookkeeping out of the latency measurement.
  window.audit = () => {
    const observer = new MutationObserver(() => {});
    observer.observe(root, {attributes:true, subtree:true, attributeFilter:["tabindex"]});
    const writes = [];
    for (const [key,day] of steps) {
      press(key);
      writes.push(observer.takeRecords().length);
      check(day);
    }
    observer.disconnect();
    return writes;
  };
}"""


def prepare(root, version):
    directory = root / version
    directory.mkdir()
    hashes = {}
    for name in ("period.js", "agent.js", "kit.css", "period.css"):
        if version == "before":
            data = subprocess.check_output(["git", "show", f"{BASE}:ui-kit/{name}"], cwd=KIT.parent)
        else:
            data = (KIT / name).read_bytes()
        (directory / name).write_bytes(data)
        hashes[name] = hashlib.sha256(data).hexdigest()
    (directory / "index.html").write_text(
        '<!doctype html><link rel="stylesheet" href="kit.css"><link rel="stylesheet" href="period.css">'
        '<main class="gk" style="width:760px"></main>')
    return dict(sha256=hashes, period_js_bytes=(directory / "period.js").stat().st_size,
                samples_ms_per_key=[], tabindex_writes=[])


def compare(browser, port, order, results):
    pages = {}
    for version in order:
        page = pages[version] = browser.new_page(viewport=VIEWPORT)
        page.goto(f"http://127.0.0.1:{port}/{version}/")
        page.evaluate(SETUP, WORKLOAD)
    for i in range(-WORKLOAD["warmups"], WORKLOAD["samples"]):
        for version in reversed(order) if i % 2 else order:
            sample = pages[version].evaluate("() => window.batch()")
            if i >= 0:
                results[version]["samples_ms_per_key"].append(sample)
    for version, page in pages.items():
        results[version]["tabindex_writes"].extend(page.evaluate("() => window.audit()"))


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp, sync_playwright() as pw:
        versions = ("before", "after")
        results = {v: prepare(Path(tmp), v) for v in versions}
        handler = partial(Handler, directory=tmp)
        with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server:
            threading.Thread(target=server.serve_forever, daemon=True).start()
            try:
                for run in range(WORKLOAD["sessions"]):
                    browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
                    chromium = browser.version
                    compare(browser, server.server_port, versions[::-1] if run % 2 else versions, results)
                    browser.close()
            finally:
                server.shutdown()
        for result in results.values():
            writes = result["tabindex_writes"]
            result["writes_per_key"] = sum(writes) / len(writes)
            samples = sorted(result["samples_ms_per_key"])
            result["summary_ms_per_key"] = dict(median=statistics.median(samples),
                                                p95=samples[math.ceil(0.95 * len(samples)) - 1])
        print(json.dumps({
            "platform": platform.platform(), "chromium": chromium, "viewport": VIEWPORT,
            "baseline": BASE, **WORKLOAD,
            "scope": "Headless Chromium. Alternate build order per session and per batch. Focus "
                     "February 1, 2024 and repeat Right, Down, Left, Up. Time synthetic keydown "
                     "creation and dispatch through forced layout per key. Exclude deferred observers "
                     "and paint. Separate audit batch per session checks focus and sole day tab stop "
                     "after each key and counts tabindex mutation records including same-value writes. "
                     "Warmups and samples per session. Median and nearest-rank p95 of batch means.",
            "results": results,
        }, separators=(",", ":")))
