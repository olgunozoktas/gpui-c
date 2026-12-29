"""Run python3 scripts/bench_tasks.py from the source tree and capture stdout."""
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
  const {mountTasks} = await import("./tasks.js");
  const host = document.querySelector("#host");
  const count = () => document.body.querySelectorAll("*").length;
  const statuses = ["todo", "doing", "done"];
  const results = {};
  const style = document.head.appendChild(document.createElement("style"));
  const alternate = rows === 90 ? "early" : "visible";
  style.textContent = rows === 90 ?
    "#host.baseline li {content-visibility:auto;contain-intrinsic-block-size:auto 6.5em}" :
    "#host.baseline li {content-visibility:visible;contain-intrinsic-block-size:none}";
  const trial = async (mode, iteration) => {
    host.classList.toggle("baseline", mode !== "default");
    const times = results[mode]?.samples_ms ?? {mount: [], edit: [], move: [], delete: [], undo: []};
    const elements = {baseline: count()};
    const measure = (record, operation, action) => {
      const start = performance.now();
      action();
      const height = host.offsetHeight;
      const elapsed = performance.now() - start;
      if (!height) throw Error("Missing layout during " + operation);
      if (record) times[operation].push(+elapsed.toFixed(3));
    };
    const tasks = Array.from({length: rows}, (_, i) => ({
      key: "t-" + i, title: "Task " + i, status: statuses[i % 3]
    }));
    const target = tasks.at(-1).key;
    const row = () => host.querySelector(`li[data-task="${target}"]`);
    const control = (parent, action) =>
      parent.querySelector(`[data-gpui-action="${action}"]`);
    const verify = (stage, status, title) => {
      const current = row();
      const expected = status ? rows : rows - 1;
      if (host.querySelectorAll("li[data-task]").length !== expected ||
          (status ? !current?.getClientRects().length ||
                    current.closest("[data-column]").dataset.column !== status ||
                    control(current, "edit").textContent.trim() !== title ||
                    control(current, "move").value !== status
                  : current !== null))
        throw Error("Unexpected board after " + stage);
      elements[stage] = count();
    };
    const time = measure.bind(null, iteration >= 0);
    let board;
    void host.offsetHeight;
    time("mount", () => {
      board = mountTasks(host, {id: "bench", tasks});
    });
    verify("mounted", "done", tasks.at(-1).title);
    const edit = control(row(), "edit");
    const updated = "Revised task";
    time("edit", () => {
      edit.click();
      const input = host.querySelector("input");
      input.value = updated;
      input.dispatchEvent(new Event("input", {bubbles: true}));
      control(host, "save").click();
    });
    verify("edited", "done", updated);
    if (document.activeElement !== edit) throw Error("Lost edit focus");
    const move = control(row(), "move");
    time("move", () => {
      move.value = "todo";
      move.dispatchEvent(new Event("change", {bubbles: true}));
    });
    verify("moved", "todo", updated);
    const remove = control(row(), "delete");
    time("delete", () => remove.click());
    verify("deleted");
    const undo = control(host, "undo");
    time("undo", () => undo.click());
    verify("restored", "todo", updated);
    if (document.activeElement !== control(row(), "edit")) throw Error("Lost undo focus");
    board.destroy();
    await Promise.resolve();
    elements.destroyed = count();
    if (host.hasChildNodes() || elements.destroyed !== elements.baseline)
      throw Error("Attached elements retained after destroy");
    await new Promise(resolve => setTimeout(resolve, 0));
    results[mode] = {rows, mode, body_descendant_elements: elements, samples_ms: times};
  };
  await document.fonts.ready;
  for (let iteration = -warmups; iteration < samples; iteration++) {
    const modes = rows === 9 ? ["default"] : iteration % 2 ? [alternate,"default"] : ["default",alternate];
    for (const mode of modes) await trial(mode, iteration);
  }
  return Object.values(results);
}"""


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def measure(browser, port, rows):
    page = browser.new_page(viewport=VIEWPORT)
    try:
        page.goto(f"http://127.0.0.1:{port}/layout.html")
        page.set_content('<!doctype html><body class="gk"><div id="host"></div></body>')
        for name in ("kit.css", "tasks.css"):
            page.add_style_tag(url=f"/{name}")
        results = page.evaluate(WORK, {"rows": rows, **WORKLOAD})
    finally:
        page.close()
    for result in results:
        result["summary_ms"] = {
            operation: {
                "median": round(statistics.median(values), 3),
                "p95": sorted(values)[math.ceil(0.95 * len(values)) - 1],
            }
            for operation, values in result["samples_ms"].items()
        }
    return results


def main():
    sizes = {name: (KIT / name).stat().st_size for name in ("tasks.js", "tasks.css")}
    handler = partial(Handler, directory=str(KIT))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            results = [r for rows in (9, 90, 360, 900) for r in measure(browser, server.server_port, rows)]
            print(json.dumps({
                "platform": platform.platform(), "chromium": browser.version,
                "viewport": VIEWPORT, **WORKLOAD, "raw_bytes": sizes,
                "scope": "Headless Chromium, equal counts per column. At 90 tasks compare early deferral with default. At 360 and 900 tasks "
                         "alternate normal CSS (default) with forced visible content (visible). "
                         "Default defers offscreen card content in lanes over 96. Mount, edit the last "
                         "Done task (click, one input event, save), move it to To do "
                         "(one change event), delete it and undo. Synchronous calls include "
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
