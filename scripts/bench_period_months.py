"""Compare warm keyboard navigation across months of 2024."""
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


BASE = "e1d4164"
WORKLOAD = dict(sessions=4, warmups=4, samples=20, keys_per_batch=22)

SETUP = """async ({keys_per_batch}) => {
  const {mountDateRangePicker} = await import("./period.js");
  const picker = mountDateRangePicker(document.querySelector("main"), {month:"2024-01"});
  const {root} = picker;
  await document.fonts.ready;
  const days = () => [...root.querySelectorAll("button[data-date]")];
  const steps = Array.from({length:keys_per_batch}, (_,i) => i < 11
    ? ["PageDown",i+2] : ["PageUp",22-i]);
  function check(month) {
    const buttons = days();
    const prefix = "2024-" + String(month).padStart(2,"0") + "-";
    if (buttons.length !== new Date(Date.UTC(2024,month,0)).getUTCDate() ||
        document.activeElement !== buttons[0] ||
        buttons.some((el,i) => el.dataset.date !== prefix + String(i+1).padStart(2,"0") ||
          el.tabIndex !== (i === 0 ? 0 : -1)))
      throw Error("Unexpected day order, focus or tab stop for " + prefix);
  }
  function press(key) {
    document.activeElement.dispatchEvent(new KeyboardEvent("keydown", {
      key, bubbles:true, cancelable:true
    }));
    void root.offsetHeight;
  }
  days()[0].focus();
  check(1);
  window.batch = () => {
    check(1);
    const start = performance.now();
    for (const [key] of steps) press(key);
    const elapsed = performance.now() - start;
    check(1);
    return +(elapsed / keys_per_batch).toFixed(6);
  };
  window.audit = () => {
    let retired = 0;
    for (const [key,month] of steps) {
      const old = days().map(el => el.dataset.gpuiId);
      press(key);
      check(month);
      if (old.some(id => picker.inspect(id) !== null))
        throw Error("Prior month ID still resolves");
      for (const [i,el] of days().entries()) {
        const id = el.dataset.gpuiId;
        if (id !== root.dataset.gpuiId + "-" + el.dataset.date ||
            picker.inspect(id)?.focused !== (i === 0))
          throw Error("Wrong live identity or focus");
      }
      retired += old.length;
    }
    return retired;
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
                samples_ms_per_key=[], retired_ids_checked=[])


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
        results[version]["retired_ids_checked"].append(page.evaluate("() => window.audit()"))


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
            samples = sorted(result["samples_ms_per_key"])
            result["summary_ms_per_key"] = dict(median=statistics.median(samples),
                                                p95=samples[math.ceil(0.95 * len(samples)) - 1])
        print(json.dumps({
            "platform": platform.platform(), "chromium": chromium, "viewport": VIEWPORT,
            "baseline": BASE, **WORKLOAD,
            "scope": "Headless Chromium. Alternate build order per session and per batch. Focus "
                     "January 1, 2024, PageDown 11 times then PageUp 11 times. Time synthetic keydown "
                     "creation and dispatch through forced layout per key. Exclude deferred observers "
                     "and paint. Separate audit batch per session checks focus and sole day tab stop "
                     "after each key and verifies live IDs and retirement of prior month IDs. "
                     "Warmups and samples per session. Median and nearest-rank p95 of batch means.",
            "results": results,
        }, separators=(",", ":")))
