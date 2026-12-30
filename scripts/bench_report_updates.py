"""Compare two built finder modules against the same performance page."""
import argparse
import base64
import hashlib
from http.server import ThreadingHTTPServer
import json
import math
from pathlib import Path
import platform
import re
import shutil
import statistics
import threading

from playwright.sync_api import expect, sync_playwright
from serve_static import make_handler


VIEWPORT = dict(width=1360, height=900)
TERM = "dashboard"
PREFIXES = [TERM[:i] for i in range(len(TERM) + 1)]
CASES = dict(typing=PREFIXES, deletes=PREFIXES[::-1],
             equivalent=[TERM, "Dashboard", " dashboard ", "DASHBOARD", "dashboard."],
             misses=["zzqx", "zzqxy", "zzqxyz", "zzqxy", "zzqx"])
WARMUPS, BATCHES, REPEATS = 3, 24, 3

SETUP = """async ({cases, repeats}) => {
  await document.fonts.ready;
  const field = document.querySelector("#report-search");
  const list = document.querySelector("#report-results");
  const status = document.querySelector("#report-status");
  field.focus();
  async function enter(value) {
    field.value = value;
    field.dispatchEvent(new Event("input", {bubbles:true}));
    await Promise.resolve();
    void document.body.offsetHeight;
  }
  window.audit = async () => {
    const snapshots = [], creations = {};
    let count = 0;
    const create = document.createElement;
    document.createElement = function(tag, ...args) {
      if (tag.toLowerCase() === "a") count++;
      return create.call(this, tag, ...args);
    };
    try {
      for (const [name, [seed,...terms]] of Object.entries(cases)) {
        await enter(seed);
        count = 0;
        for (const term of terms) {
          await enter(term);
          const links = [...list.querySelectorAll("a")];
          const hits = links.map(a => {
            const id = a.dataset.gpuiId;
            if (id !== "report-hit-" + a.hash.slice(1) || !document.getElementById(a.hash.slice(1)) ||
                a.dataset.gpuiAction !== "navigate" || JSON.parse(a.dataset.gpuiState).disabled !== false)
              throw Error("Invalid report link");
            return [id, a.hash, a.textContent];
          });
          const state = JSON.parse(field.dataset.gpuiState);
          if (document.activeElement !== field || field.value !== term || state.filled !== !!term ||
              list.hidden !== !links.length || !!links.length !== (!!term && name !== "misses") ||
              new Set(hits.map(hit => hit[0])).size !== hits.length)
            throw Error("Invalid report results for " + term);
          snapshots.push({hits, state, hidden:list.hidden, status:status.textContent});
        }
        creations[name] = count;
      }
    } finally {
      delete document.createElement;
    }
    return {snapshots, creations};
  };
  window.batch = async () => {
    const results = {};
    for (const [name,[seed,...terms]] of Object.entries(cases)) {
      let elapsed = 0;
      for (let i=0; i<repeats; i++) {
        await enter(seed);
        const start = performance.now();
        for (const term of terms) await enter(term);
        elapsed += performance.now() - start;
      }
      results[name] = +(elapsed / (terms.length * repeats)).toFixed(6);
    }
    return results;
  };
}"""


def fixture(root, modules):
    # Both pages receive identical bytes and Chromium checks either known module.
    pins = " ".join("sha384-" + base64.b64encode(hashlib.sha384(data).digest()).decode()
                    for data in modules.values())
    html = (root / "performance/index.html").read_text()
    shared, count = re.subn(r'(<script type="module" src="./finder\.js[^"]*" integrity=")[^"]+',
                            lambda match: match[1] + pins, html)
    if count != 1:
        raise ValueError("Expected one versioned finder module with integrity metadata")
    return shared.encode()


def serve_module(data):
    return lambda route: route.fulfill(body=data, content_type="text/javascript")


def compare(browser, url, html, modules):
    pages, results, errors = {}, {}, []
    for version, data in modules.items():
        page = pages[version] = browser.new_page(viewport=VIEWPORT, reduced_motion="reduce")
        page.on("pageerror", lambda error: errors.append(str(error)))
        page.route(url, lambda route: route.fulfill(body=html, content_type="text/html; charset=utf-8"))
        page.route(re.compile(r"/performance/finder\.js(?:\?.*)?$"),
                   serve_module(data))
        page.goto(url)
        expect(page.locator("#report-search")).to_be_visible()
        page.evaluate(SETUP, dict(cases=CASES, repeats=REPEATS))
        results[version] = dict(sha256=hashlib.sha256(data).hexdigest(), bytes=len(data),
                                workloads={key: dict(samples_ms_per_input=[]) for key in CASES})
    for i in range(-WARMUPS, BATCHES):
        for version in reversed(pages) if i % 2 else pages:
            batch = pages[version].evaluate("() => window.batch()")
            if i >= 0:
                for name, elapsed in batch.items():
                    results[version]["workloads"][name]["samples_ms_per_input"].append(elapsed)
    audits = {version: page.evaluate("() => window.audit()") for version, page in pages.items()}
    if errors:
        raise RuntimeError(errors)
    if audits["before"]["snapshots"] != audits["after"]["snapshots"]:
        raise RuntimeError("Ordered report results or search state differ")
    for version, result in results.items():
        for name, row in result["workloads"].items():
            samples = sorted(row["samples_ms_per_input"])
            row["summary_ms_per_input"] = dict(median=statistics.median(samples),
                                               p95=samples[math.ceil(0.95 * len(samples)) - 1])
            count = row["links_created"] = audits[version]["creations"][name]
            row["creations_per_input"] = count / (len(CASES[name]) - 1)
    return results


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    args = parser.parse_args()
    modules = {key: (root / "performance/finder.js").read_bytes() for key, root in vars(args).items()}
    html = fixture(args.before, modules)

    class Handler(make_handler(str(args.before.resolve()), "/gpui-c/")):
        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            url = f"http://127.0.0.1:{server.server_port}/gpui-c/performance/"
            results = compare(browser, url, html, modules)
            print(json.dumps({
                "platform": platform.platform(), "chromium": browser.version, "viewport": VIEWPORT,
                "html_sha256": hashlib.sha256(html).hexdigest(), "cases": CASES,
                "warmups": WARMUPS, "batches": BATCHES, "repeats": REPEATS,
                "scope": "Headless Chromium, baseline HTML with both finder integrity pins and "
                         "baseline dependencies. Alternate build order each batch. Exclude first "
                         "query of each sequence as setup. Include value assignment, input dispatch, "
                         "metadata microtasks and forced layout. Exclude paint. Median and nearest-rank "
                         "p95 of batch means. Count document.createElement('a') in one separate warm "
                         "pass per sequence and verify ordered hits and status.",
                "results": results,
            }, separators=(",", ":")))
            browser.close()
        finally:
            server.shutdown()
