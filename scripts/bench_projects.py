"""Run python3 scripts/bench_projects.py from the source tree and capture stdout."""
import json
import math
import platform
import shutil
import statistics
import threading
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import sync_playwright

KIT = Path(__file__).resolve().parents[1] / "ui-kit"
VIEWPORT = {"width": 1360, "height": 900}
WORKLOAD = {"warmups": 2, "samples": 20}

WORK = """async ({rows, warmups, samples}) => {
  const {mountProjects} = await import("./projects.js");
  const host = document.querySelector("#host");
  const count = () => document.body.querySelectorAll("*").length;
  const visible = () => [...host.querySelectorAll("li[data-project]")]
    .filter(row => row.getClientRects().length);
  const times = {mount: [], search: [], clear: [], pin: []};
  const elements = {baseline: count()};
  const measure = (record, operation, action) => {
    const start = performance.now();
    action();
    const height = host.offsetHeight;
    const elapsed = performance.now() - start;
    if (!height) throw Error("Missing layout during " + operation);
    if (record) times[operation].push(+elapsed.toFixed(3));
  };
  await document.fonts.ready;
  for (let iteration = -warmups; iteration < samples; iteration++) {
    const projects = Array.from({length: rows}, (_, i) => ({
      key: "p-" + i,
      name: (i === rows - 1 ? "Atlas " : "Project ") + i,
      status: ["active", "paused", "complete"][i % 3]
    }));
    const target = projects[rows - 1].key;
    const time = measure.bind(null, iteration >= 0);
    let panel;
    void host.offsetHeight;
    time("mount", () => {
      panel = mountProjects(host, {id: "bench", projects, onOpen() {}});
    });
    const initial = visible();
    if (initial.length !== rows || initial.at(-1).dataset.project !== target)
      throw Error("Unexpected initial project order");
    elements.mounted = count();
    const input = host.querySelector("input");
    const edit = value => {
      input.value = value;
      input.dispatchEvent(new Event("input", {bubbles: true}));
    };
    time("search", () => edit("atlas"));
    const filtered = visible();
    if (filtered.length !== 1 || filtered[0].dataset.project !== target)
      throw Error("Unexpected filtered results");
    elements.filtered = count();
    time("clear", () => edit(""));
    const restored = visible();
    if (restored.length !== rows || restored.at(-1).dataset.project !== target)
      throw Error("Search failed to restore rows");
    const button = restored.at(-1).querySelector('button[data-gpui-action="pin"]');
    time("pin", () => button.click());
    await Promise.resolve();
    const pinned = visible();
    if (pinned.length !== rows || pinned[0].dataset.project !== target)
      throw Error("Pin failed to promote last row");
    panel.destroy();
    await Promise.resolve();
    elements.destroyed = count();
    if (host.hasChildNodes() || elements.destroyed !== elements.baseline)
      throw Error("Attached elements retained after destroy");
    await new Promise(resolve => setTimeout(resolve, 0));
  }
  return {rows, body_descendant_elements: elements, samples_ms: times};
}"""


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def measure(browser, port, rows):
    page = browser.new_page(viewport=VIEWPORT)
    try:
        page.goto(f"http://127.0.0.1:{port}/layout.html")
        page.set_content('<!doctype html><body class="gk"><div id="host"></div></body>')
        for name in ("kit.css", "projects.css"):
            page.add_style_tag(url=f"/{name}")
        result = page.evaluate(WORK, {"rows": rows, **WORKLOAD})
    finally:
        page.close()
    result["summary_ms"] = {
        operation: {
            "median": round(statistics.median(values), 3),
            "p95": sorted(values)[math.ceil(0.95 * len(values)) - 1],
        }
        for operation, values in result["samples_ms"].items()
    }
    return result


def main():
    sizes = {name: (KIT / name).stat().st_size for name in ("projects.js", "projects.css")}
    handler = partial(Handler, directory=str(KIT))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            results = [measure(browser, server.server_port, rows) for rows in (12, 120, 1000)]
            print(json.dumps({
                "platform": platform.platform(), "chromium": browser.version,
                "viewport": VIEWPORT, **WORKLOAD, "raw_bytes": sizes,
                "scope": "Headless Chromium, default view. Mount, narrow to the last row with "
                         "one input event, clear, then click its pin. Synchronous calls include "
                         "forced layout and exclude imports, data generation, deferred observers "
                         "and presentation. Nearest-rank p95. Element counts include the host "
                         "and exclude detached nodes and heap. Bytes exclude shared dependencies.",
                "results": results,
            }, indent=2))
            browser.close()
        finally:
            server.shutdown()


if __name__ == "__main__":
    main()
