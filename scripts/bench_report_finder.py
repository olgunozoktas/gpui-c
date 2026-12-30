"""Compare cold performance page assets and time new finder input through DOM updates."""
import argparse
import gzip
from http.server import ThreadingHTTPServer
import json
import math
from pathlib import Path
import secrets
import shutil
import statistics
import threading

from playwright.sync_api import expect, sync_playwright
from serve_static import make_handler


SEARCH = """async ({terms, warmup, blocks, repeats}) => {
  const field = document.querySelector('#report-search');
  const headings = [...document.querySelectorAll('.perf-panel h2[id], #desktop, #upstream')];
  const expected = terms.map(term => headings.filter(h => {
    const topic = document.getElementById(h.closest('.perf-panel').getAttribute('aria-labelledby'));
    return [h.id, h.textContent, topic.textContent].join(' ').toLowerCase().includes(term);
  }).map(h => '#' + h.id).sort());
  if (expected.slice(0, -1).some(ids => !ids.length) || expected.at(-1).length)
    throw Error('Expected three hits and one miss');
  const samples = [];
  for (let block = -warmup; block < blocks; block++) {
    let elapsed = 0;
    for (let i = 0; i < repeats; i++) {
      for (const [j, term] of terms.entries()) {
        field.value = term;
        const event = new Event('input', {bubbles: true});
        const start = performance.now();
        field.dispatchEvent(event);
        // Drain the agent binding observer for every simulated keystroke.
        await Promise.resolve();
        elapsed += performance.now() - start;
        const ids = [...document.querySelectorAll('#report-results a')].map(a => a.hash).sort();
        if (ids.length !== expected[j].length || ids.some((id, k) => id !== expected[j][k]))
          throw Error('Unexpected results for ' + term + ': ' + ids);
      }
    }
    if (block >= 0) samples.push(elapsed / (terms.length * repeats));
  }
  return {headings: headings.length, matches: expected.map(ids => ids.length), block_ms_per_query: samples};
}"""


def assets(page, root):
    paths = page.evaluate("""() => performance.getEntriesByType('resource')
      .map(r => new URL(r.name).pathname.slice('/gpui-c/'.length))
      .filter(path => /[.](css|m?js)$/.test(path)).sort()""")
    files = {}
    for path in ["performance/index.html", *paths]:
        data = (root / path).read_bytes()
        files[path] = {"bytes": len(data), "gzip_bytes": len(gzip.compress(data, compresslevel=9, mtime=0))}
    return {"files": files, "bytes": sum(row["bytes"] for row in files.values()),
            "gzip_bytes": sum(row["gzip_bytes"] for row in files.values())}


def measure(browser, root, workload=None):
    class Handler(make_handler(str(root), "/gpui-c/")):
        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        page = browser.new_page(viewport={"width": 1360, "height": 900})
        errors = []
        page.on("pageerror", lambda error: errors.append(str(error)))
        page.on("requestfailed", lambda req: errors.append(req.url))
        page.on("response", lambda res: errors.append(res.url) if res.status >= 400 or "/wasm/" in res.url else None)
        try:
            page.goto(f"http://127.0.0.1:{server.server_port}/gpui-c/performance/")
            expect(page.locator("#perf-tab-desktop")).to_have_attribute("aria-selected", "true")
            if workload:
                expect(page.locator("#report-search")).to_be_visible()
                workload.update(page.evaluate(SEARCH, workload))
                samples = workload["block_ms_per_query"]
                workload.update(median_ms=statistics.median(samples), p95_ms=sorted(samples)[math.ceil(0.95 * len(samples)) - 1])
            sizes = assets(page, root)
            if errors:
                raise RuntimeError(errors)
            return sizes
        finally:
            page.close()
            server.shutdown()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("OLD_SITE", type=Path)
    parser.add_argument("NEW_SITE", type=Path)
    args = parser.parse_args()
    search = dict(terms=["inventory", "combobox", "dialog", secrets.token_hex(12)],
                  warmup=3, blocks=30, repeats=25,
                  scope="Input dispatch including DOM and metadata microtasks, excluding validation, layout and paint")
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        before = measure(browser, args.OLD_SITE)
        after = measure(browser, args.NEW_SITE, search)
        delta = {key: after[key] - before[key] for key in ("bytes", "gzip_bytes")}
        print(json.dumps(dict(chromium=browser.version, before=before, after=after,
                              delta=delta, search=search), indent=2))
        browser.close()
