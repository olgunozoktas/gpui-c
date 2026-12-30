"""Compare warm search on the generated Android guide across two site builds."""
import argparse
from contextlib import ExitStack, contextmanager
import hashlib
from http.server import ThreadingHTTPServer
import json
import math
from pathlib import Path
import platform
import shutil
import statistics
import threading

from playwright.sync_api import expect, sync_playwright
from serve_static import make_handler


VIEWPORT = dict(width=1360, height=850)
ROUTE = "/gpui-c/platforms/android/"
TERM = "data table"
PREFIXES = [TERM[:n] for n in range(len(TERM) + 1)]
# The first value primes the previous state outside the timing window.
CASES = dict(typing=PREFIXES, deletes=PREFIXES[::-1],
             aliases=[TERM, "data-table", "data_table", "DATA TABLE", " data  table "],
             misses=["zzqx", "zzqxy", "zzqxyz", "zzqxy", "zzqx"])
WARMUPS, BATCHES, REPEATS = 4, 40, 8

SETUP = """({cases, repeats, layout}) => {
  const input = document.querySelector("#site-search");
  const box = document.querySelector("#search-results");
  const status = document.querySelector("#search-status");
  let records = 0;
  const observer = new MutationObserver(list => { records += list.length; });
  observer.observe(box, {childList:true});
  async function enter(value) {
    input.value = value;
    input.dispatchEvent(new Event("input", {bubbles:true}));
    await Promise.resolve();
    if (layout) void document.body.offsetHeight;
  }
  window.audit = async () => {
    const snapshots = [];
    for (const [name, terms] of Object.entries(cases)) {
      for (const term of terms) {
        await enter(term);
        const links = [...box.querySelectorAll("a")];
        const state = JSON.parse(input.dataset.gpuiState);
        const n = links.length;
        const expected = !term ? "" : n ? n + (n === 1 ? " result" : " results") +
          " shown. Use the arrow keys to navigate." : "No matches";
        if (document.activeElement !== input || input.value !== term || box.hidden !== !term ||
            status.textContent !== expected || input.dataset.gpuiId !== "docs-search" ||
            input.dataset.gpuiAction !== "set" || state.filled !== !!term || state.disabled !== false ||
            n > 10 || (name === "misses" ? n || box.textContent !== expected : !!term !== !!n) ||
            (!term && box.childElementCount) ||
            (name === "aliases" && links[0]?.dataset.gpuiId !== "search-hit-data-table"))
          throw Error("Invalid search state for " + name + " / " + term);
        const hits = links.map(link => {
          const {gpuiId:id, gpuiAction:action, gpuiState, gpuiActions} = link.dataset;
          const state = JSON.parse(gpuiState);
          if (!id.startsWith("search-hit-") || action !== "navigate" ||
              !JSON.parse(gpuiActions).includes(action) || state.disabled !== false)
            throw Error("Invalid search link metadata");
          return {id, action, state, text:link.textContent, href:link.getAttribute("href")};
        });
        if (new Set(hits.map(h => h.id)).size !== n) throw Error("Duplicate search hit");
        if ("expanded" in state && state.expanded !== !box.hidden) throw Error("Stale search visibility");
        delete state.expanded; // Compare shared fields against the earlier schema.
        snapshots.push({term, hits, state, status:status.textContent, hidden:box.hidden});
      }
    }
    return snapshots;
  };
  window.batch = async () => {
    const results = {};
    for (const [name,[seed,...terms]] of Object.entries(cases)) {
      let elapsed = 0, mutations = 0;
      for (let i=0; i<repeats; i++) {
        await enter(seed);
        records = 0;
        const start = performance.now();
        for (const term of terms) await enter(term);
        elapsed += performance.now() - start;
        mutations += records;
      }
      results[name] = {ms:+(elapsed / (terms.length * repeats)).toFixed(7), mutations};
    }
    return results;
  };
}"""


@contextmanager
def site(browser, root, layout):
    class Handler(make_handler(str(root.resolve()), "/gpui-c/")):
        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        page = browser.new_page(viewport=VIEWPORT)
        errors = []
        page.on("pageerror", lambda error: errors.append(str(error)))
        try:
            page.goto(f"http://127.0.0.1:{server.server_port}{ROUTE}")
            page.locator("#site-search").fill(TERM)
            expect(page.locator("#search-results a").first).to_have_attribute("data-gpui-id", "search-hit-data-table")
            page.evaluate(SETUP, dict(cases=CASES, repeats=REPEATS, layout=layout))
            yield page
            if errors:
                raise RuntimeError(errors)
        finally:
            page.close()
            server.shutdown()


def compare(browser, builds, layout):
    results = {}
    with ExitStack() as stack:
        pages = {}
        for version, root in builds.items():
            hashes = {name: hashlib.sha256((root / name).read_bytes()).hexdigest()
                      for name in ("platforms/android/index.html", "assets/docs-app.js", "assets/search-index.json")}
            workloads = {name: dict(samples_ms_per_input=[], mutations_per_batch=[]) for name in CASES}
            results[version] = dict(sha256=hashes, workloads=workloads)
            pages[version] = stack.enter_context(site(browser, root, layout))
        reference = pages["before"].evaluate("() => window.audit()")
        if pages["after"].evaluate("() => window.audit()") != reference:
            raise RuntimeError("Ordered hits, metadata or input state differ across builds")
        for i in range(-WARMUPS, BATCHES):
            for version in reversed(pages) if i % 2 else pages:
                batch = pages[version].evaluate("() => window.batch()")
                if i >= 0:
                    for name, sample in batch.items():
                        row = results[version]["workloads"][name]
                        row["samples_ms_per_input"].append(sample["ms"])
                        row["mutations_per_batch"].append(sample["mutations"])
        for version, page in pages.items():
            if page.evaluate("() => window.audit()") != reference:
                raise RuntimeError("Search results changed during benchmark: " + version)
    for result in results.values():
        for name, row in result["workloads"].items():
            samples = sorted(row["samples_ms_per_input"])
            row["summary_ms_per_input"] = dict(median=statistics.median(samples),
                                               p95=samples[math.ceil(0.95 * len(samples)) - 1])
            total = row["mutations_total"] = sum(row["mutations_per_batch"])
            row["mutations_per_input"] = total / (BATCHES * REPEATS * (len(CASES[name]) - 1))
    return results


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument("--layout", action="store_true", help="Force layout after every input")
    builds = vars(parser.parse_args())
    layout = builds.pop("layout")
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        results = compare(browser, builds, layout)
        print(json.dumps({
            "layout_per_input": layout, "platform": platform.platform(), "chromium": browser.version, "viewport": VIEWPORT,
            "route": ROUTE, "warmups": WARMUPS, "batches": BATCHES, "repeats": REPEATS, "cases": CASES,
            "scope": "Headless Chromium with warm index. Alternate build order per batch. First term "
                     "of each sequence seeds the prior state outside timing. Include value assignment, "
                     "input dispatch, metadata microtasks and direct childList observation on results. "
                     "When layout_per_input is true force layout after each input. Otherwise include only "
                     "incidental synchronous layout. Exclude audits, paint and device input. "
                     "Median and nearest-rank p95 of batch means.",
            "results": results,
        }, separators=(",", ":")))
        browser.close()
