"""Run python3 scripts/bench_project_pages.py from the source tree and capture stdout."""
import json
import math
import platform
import shutil
import statistics
import threading
from functools import partial
from http.server import ThreadingHTTPServer

from playwright.sync_api import sync_playwright

from bench_projects import Handler, KIT, VIEWPORT, WORKLOAD

WORK = """async ({rows, warmups, samples}) => {
  const {mountProjects} = await import("./projects.js");
  const host = document.querySelector("#host");
  const count = () => document.body.querySelectorAll("*").length;
  const pageSize = 12;
  const result = size => ({
    rows, pageSize: size, body_descendant_elements: {baseline: count()},
    samples_ms: {mount: [], search: [], clear: [], pin: []}
  });
  const full = result(null), paged = result(pageSize);
  const pages = Math.ceil(rows / pageSize);
  if (pages > 1) Object.assign(paged.samples_ms, {next: [], previous: []});

  async function trial(run, iteration) {
    const elements = run.body_descendant_elements;
    const limit = run.pageSize ?? rows;
    const projects = Array.from({length: rows}, (_, i) => ({
      key: "p-" + i,
      name: (i === rows - 1 ? "Atlas " : "Project ") + i,
      status: ["active", "paused", "complete"][i % 3]
    }));
    const keys = projects.map(p => p.key);
    const options = {id: "bench", projects, onOpen() {}};
    if (run.pageSize) options.pageSize = run.pageSize;
    const time = (operation, action) => {
      const start = performance.now();
      action();
      const height = host.offsetHeight;
      const elapsed = performance.now() - start;
      if (!height) throw Error("Missing layout during " + operation);
      if (iteration >= 0) run.samples_ms[operation].push(+elapsed.toFixed(3));
    };
    function check(expected) {
      const cards = [...host.querySelectorAll("li[data-project]")];
      const visible = cards.filter(row => row.getClientRects().length);
      if (cards.length > limit || count() > elements.mounted ||
          visible.length !== expected.length ||
          visible.some((row, i) => row.dataset.project !== expected[i]))
        throw Error("Unexpected attached count or project order for " + expected[0]);
      return visible;
    }
    let panel;
    void host.offsetHeight;
    time("mount", () => { panel = mountProjects(host, options); });
    elements.mounted = count();
    check(keys.slice(0, limit));
    const input = host.querySelector("input");
    const edit = value => {
      input.value = value;
      input.dispatchEvent(new Event("input", {bubbles: true}));
    };
    time("search", () => edit("atlas"));
    check(keys.slice(-1));
    elements.filtered = count();
    time("clear", () => edit(""));
    const restored = check(keys.slice(0, limit));
    const pin = restored[pageSize - 1].querySelector('button[data-gpui-action="pin"]');
    time("pin", () => pin.click());
    await Promise.resolve();
    keys.unshift(...keys.splice(pageSize - 1, 1));
    check(keys.slice(0, limit));
    if (run.pageSize && pages > 1) {
      const button = action => host.querySelector('button[data-gpui-action="' + action + '"]');
      const next = button("next");
      time("next", () => next.click());
      check(keys.slice(limit, 2 * limit));
      const previous = button("previous");
      time("previous", () => previous.click());
      check(keys.slice(0, limit));
    }
    // Traverse once outside the timed workload, including a partial final page.
    if (run.pageSize && iteration === samples - 1) {
      for (let i = 1; i < pages; i++) {
        host.querySelector('button[data-gpui-action="next"]').click();
        await Promise.resolve();
        check(keys.slice(i * limit, (i + 1) * limit));
      }
      run.pages_checked = pages;
      elements.last_page = count();
    }
    panel.destroy();
    await Promise.resolve();
    elements.destroyed = count();
    if (host.hasChildNodes() || elements.destroyed !== elements.baseline)
      throw Error("Attached elements retained after destroy");
    await new Promise(resolve => setTimeout(resolve, 0));
  }
  await document.fonts.ready;
  for (let i = -warmups; i < samples; i++)
    for (const run of i % 2 ? [paged, full] : [full, paged]) await trial(run, i);
  return [full, paged];
}"""


def measure(browser, port, rows):
    page = browser.new_page(viewport=VIEWPORT)
    try:
        page.goto(f"http://127.0.0.1:{port}/layout.html")
        page.set_content('<!doctype html><body class="gk"><div id="host"></div></body>')
        for name in ("kit.css", "projects.css"):
            page.add_style_tag(url=f"/{name}")
        pair = page.evaluate(WORK, {"rows": rows, **WORKLOAD})
    finally:
        page.close()
    for result in pair:
        result["summary_ms"] = {
            operation: {
                "median": round(statistics.median(values), 3),
                "p95": sorted(values)[math.ceil(0.95 * len(values)) - 1],
            }
            for operation, values in result["samples_ms"].items()
        }
    return pair


def main():
    sizes = {name: (KIT / name).stat().st_size for name in ("projects.js", "projects.css")}
    handler = partial(Handler, directory=str(KIT))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            results = []
            for rows in (12, 120, 1000):
                results.extend(measure(browser, server.server_port, rows))
            print(json.dumps({
                "platform": platform.platform(), "chromium": browser.version,
                "viewport": VIEWPORT, **WORKLOAD, "raw_bytes": sizes,
                "scope": "Headless Chromium grid, alternating default (pageSize omitted, "
                         "reported as null) and 12-card pages. Mount, search for the last "
                         "record, clear, pin the twelfth record. Paging defers off-page "
                         "rendering. Next and previous measure the first round trip. "
                         "One untimed traversal checks all pages. Timings include forced "
                         "layout and exclude imports, fixture generation, checks, deferred "
                         "observers and presentation. Nearest-rank p95. Body descendants "
                         "include the host and exclude detached nodes and heap. Bytes "
                         "exclude shared dependencies.",
                "results": results,
            }, indent=2))
            browser.close()
        finally:
            server.shutdown()


if __name__ == "__main__":
    main()
