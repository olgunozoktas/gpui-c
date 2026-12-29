"""Run python3 scripts/bench_project_jump.py from the source tree and capture stdout."""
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

WORK = """async ({rows, pageSize, warmups, samples}) => {
  const {mountProjects} = await import("./projects.js");
  const host = document.querySelector("#host");
  const count = () => document.body.querySelectorAll("*").length;
  const last = Math.ceil(rows / pageSize);
  const result = (route, edits, clicks) => ({
    route, rows, pageSize, destination_page: last,
    journey_operations: {edits, clicks, total: edits + clicks},
    body_descendant_elements: {baseline: count()},
    samples_ms: {mount: [], next: [], previous: [], journey: []}
  });
  const sequential = result("next", 0, last - 1);
  const direct = result("jump", 1, 1);
  const layout = () => {
    if (!host.offsetHeight) throw Error("Missing layout");
  };
  async function trial(run, iteration) {
    const projects = Array.from({length: rows}, (_, i) => ({
      key: "p-" + i,
      name: (i === rows - 1 ? "Atlas " : "Project ") + i,
      status: ["active", "paused", "complete"][i % 3]
    }));
    const options = {id: "bench", projects, pageSize, onOpen() {}};
    const elements = run.body_descendant_elements;
    function time(operation, action) {
      const start = performance.now();
      action();
      const elapsed = performance.now() - start;
      if (iteration >= 0) run.samples_ms[operation].push(+elapsed.toFixed(3));
    }
    function check(page, expectFocus = true) {
      const cards = [...host.querySelectorAll("li[data-project]")];
      const start = (page - 1) * pageSize;
      if (cards.length !== Math.min(pageSize, rows - start) ||
          cards.some((card, i) => card.dataset.project !== "p-" + (start + i) ||
                     !card.getClientRects().length))
        throw Error("Unexpected project order or card count on page " + page);
      if (expectFocus &&
          document.activeElement !== cards[0].querySelector('button[data-gpui-action="open"]'))
        throw Error("Expected focus on the first project on page " + page);
    }
    let panel;
    void host.offsetHeight;
    time("mount", () => {
      panel = mountProjects(host, options);
      layout();
    });
    elements.mounted = count();
    check(1, false);
    const next = host.querySelector('button[data-gpui-action="next"]');
    const previous = host.querySelector('button[data-gpui-action="previous"]');
    const input = host.querySelector('input[inputmode="numeric"]');
    const jump = host.querySelector('button[data-gpui-action="jump"]');
    const advance = () => {
      next.click();
      layout();
    };
    time("next", advance);
    check(2);
    time("previous", () => {
      previous.click();
      layout();
    });
    check(1);
    time("journey", () => {
      if (run === sequential) {
        for (let page = 1; page < last; page++) advance();
      } else {
        input.value = String(last);
        input.dispatchEvent(new Event("input", {bubbles: true}));
        layout();
        jump.click();
        layout();
      }
    });
    check(last);
    await Promise.resolve();
    check(last);
    elements.last_page = count();
    panel.destroy();
    await Promise.resolve();
    elements.destroyed = count();
    if (host.hasChildNodes() || elements.destroyed !== elements.baseline)
      throw Error("Attached elements retained after destroy");
    await new Promise(resolve => setTimeout(resolve, 0));
  }
  await document.fonts.ready;
  for (let i = -warmups; i < samples; i++)
    for (const run of i % 2 ? [direct, sequential] : [sequential, direct]) await trial(run, i);
  return [sequential, direct];
}"""


def measure(browser, port):
    page = browser.new_page(viewport=VIEWPORT)
    try:
        page.goto(f"http://127.0.0.1:{port}/layout.html")
        page.set_content('<!doctype html><body class="gk"><div id="host"></div></body>')
        for name in ("kit.css", "projects.css"):
            page.add_style_tag(url=f"/{name}")
        pair = page.evaluate(WORK, {"rows": 1000, "pageSize": 12, **WORKLOAD})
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
            results = measure(browser, server.server_port)
            print(json.dumps({
                "platform": platform.platform(), "chromium": browser.version,
                "viewport": VIEWPORT, **WORKLOAD, "raw_bytes": sizes,
                "scope": "Headless Chromium grid, alternating route order within pairs. "
                         "Both routes use the same build and start with a separately timed "
                         "mount and Next/Previous round trip. Journey counts programmatic "
                         "operations from first to last page. One edit sets the entire value "
                         "and dispatches one input event. Layout forced after mount and each "
                         "operation. Timings exclude imports, fixtures, checks, deferred "
                         "observers, presentation and human input time. Nearest-rank p95. "
                         "Body descendants include the host and exclude detached nodes and "
                         "heap. Bytes exclude shared dependencies.",
                "results": results,
            }, indent=2))
            browser.close()
        finally:
            server.shutdown()


if __name__ == "__main__":
    main()
