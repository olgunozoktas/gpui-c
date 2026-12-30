"""Compare report links copied after scrolling within the Web tab."""
import argparse
from http.server import ThreadingHTTPServer
import json
import math
from pathlib import Path
import shutil
import statistics
import threading

from playwright.sync_api import expect, sync_playwright
from serve_static import make_handler


SHARE = """async ({targets, warmup, rounds}) => {
  await document.fonts.ready;
  const frame = () => new Promise(resolve => requestAnimationFrame(resolve));
  const share = document.querySelector('#report-share');
  const initial = location.href;
  const length = history.length;
  let history_mutations = 0;
  for (const method of ['pushState', 'replaceState']) {
    const original = history[method];
    history[method] = function(...args) {
      history_mutations++;
      return original.apply(this, args);
    };
  }
  let start, elapsed, copied, writes;
  Object.defineProperty(navigator, 'clipboard', {value: {
    async writeText(text) {
      elapsed = performance.now() - start;
      copied = text;
      writes++;
    }
  }});
  const samples_ms = [], fragments = [];
  let correct = 0;
  for (let round = -warmup; round < rounds; round++) {
    for (const id of targets) {
      const heading = document.querySelector('#perf-panel-web h2#' + id);
      // Dismiss the previous confirmation so each click starts with the same layout.
      heading.dispatchEvent(new PointerEvent('pointerdown', {bubbles:true}));
      heading.scrollIntoView({block:'start', behavior:'instant'});
      await frame();
      await frame();
      const margin = parseFloat(getComputedStyle(heading).scrollMarginTop);
      if (Math.abs(heading.getBoundingClientRect().top - margin) > 1)
        throw new Error('Heading did not align: ' + id);
      writes = 0;
      start = performance.now();
      share.click();
      if (writes !== 1) throw new Error('Expected one synchronous clipboard request');
      await frame();
      if (location.href !== initial || history.length !== length)
        throw new Error('Navigation during sharing');
      if (round < 0) continue;
      const fragment = new URL(copied).hash.slice(1);
      if (fragment === id) correct++;
      fragments.push(fragment);
      samples_ms.push(Number(elapsed.toFixed(3)));
    }
  }
  return {correct, total: samples_ms.length, history_mutations, fragments, samples_ms};
}"""


def measure(browser, root, workload):
    class Handler(make_handler(str(root), "/gpui-c/")):
        def log_message(self, *_):
            pass

    results = []
    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            for width, height in [(1360, 900), (390, 844)]:
                page = browser.new_page(viewport={"width": width, "height": height}, reduced_motion="reduce")
                errors = []
                page.on("pageerror", lambda error: errors.append(str(error)))
                try:
                    url = f"http://127.0.0.1:{server.server_port}/gpui-c/performance/"
                    page.goto(url + "#" + workload["start"])
                    expect(page.locator("#perf-tab-web")).to_have_attribute("aria-selected", "true")
                    expect(page.locator("#report-share")).to_be_visible()
                    expect(page.locator("#" + workload["start"])).to_be_in_viewport()
                    row = page.evaluate(SHARE, workload)
                    if errors:
                        raise RuntimeError(errors)
                    samples = sorted(row["samples_ms"])
                    row.update(viewport=f"{width}x{height}", median_ms=statistics.median(samples),
                               p95_ms=samples[math.ceil(len(samples) * 0.95) - 1])
                    results.append(row)
                finally:
                    page.close()
        finally:
            server.shutdown()
    return results


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("OLD_SITE", type=Path)
    parser.add_argument("NEW_SITE", type=Path)
    args = parser.parse_args()
    workload = dict(start="inventory-profile", warmup=1, rounds=6,
                    targets=["table-cells", "seek-clock", "table-scroll", "table-seek", "table-jumps"],
                    scope="Reduced motion, DOM click to simulated writeText entry, excluding scroll, clipboard I/O and paint")
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        before = measure(browser, args.OLD_SITE, workload)
        after = measure(browser, args.NEW_SITE, workload)
        print(json.dumps(dict(chromium=browser.version, **workload, before=before, after=after),
                         separators=(",", ":")))
        browser.close()
    if any(row["correct"] != row["total"] or row["history_mutations"] for row in after):
        raise SystemExit("Incorrect copied link or history mutation on NEW_SITE")
