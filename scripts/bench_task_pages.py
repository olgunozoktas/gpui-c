"""Run python3 scripts/bench_task_pages.py from the source tree and capture stdout."""
import json
import math
import platform
import shutil
import statistics
import threading
from functools import partial
from http.server import ThreadingHTTPServer

from playwright.sync_api import sync_playwright

from bench_tasks import Handler, KIT, VIEWPORT

WORKLOAD = {"warmups": 2, "samples": 12}

WORK = """async ({rows, distribution, warmups, samples}) => {
  const {mountTasks} = await import("./tasks.js");
  const host = document.querySelector("#host");
  const count = () => document.body.querySelectorAll("*").length;
  const control = (parent, name) => parent.querySelector(`[data-gpui-action="${name}"]`);
  const lane = status => host.querySelector(`section[data-column="${status}"]`);
  const statuses = ["todo", "doing", "done"];
  const tasks = Array.from({length: rows}, (_, i) => ({
    key: "t-" + i, title: "Task " + i,
    status: distribution === "balanced" ? statuses[i % 3] : "todo"
  }));
  const result = (mode, pageSize) => ({
    rows, distribution, mode, pageSize, body_descendant_elements: {baseline: count()},
    samples_ms: {mount: [], edit: [], move: [], delete: [], undo: []}
  });
  const full = result("default", null), paged = result("paged", 6);
  if (rows > 9) paged.samples_ms.next = [];

  async function trial(run, iteration, traverse = false) {
    const elements = run.body_descendant_elements;
    const options = {id: "bench", tasks: tasks.map(task => ({...task}))};
    if (run.pageSize) options.pageSize = run.pageSize;
    const limit = run.pageSize ?? rows;
    const keys = Object.fromEntries(statuses.map(status =>
      [status, tasks.filter(task => task.status === status).map(task => task.key)]));
    const pages = status => Math.ceil(keys[status].length / limit);
    const current = {todo: 1, doing: 1, done: 1};
    const target = () => host.querySelector('li[data-task="t-0"]');
    const checkFocus = el => {
      if (!el || document.activeElement !== el) throw Error("Unexpected board focus");
    };
    function check(stage) {
      const progress = host.querySelector("progress");
      if (progress.max !== rows - Number(stage === "deleted") || progress.value !== keys.done.length)
        throw Error("Wrong global progress after " + stage);
      for (const status of statuses) {
        const section = lane(status);
        const start = (current[status] - 1) * limit;
        const expected = keys[status].slice(start, start + limit);
        const cards = section.querySelectorAll("li[data-task]");
        if (section.querySelector("span").textContent !== String(keys[status].length) ||
            cards.length !== expected.length ||
            expected.some((key, i) => cards[i].dataset.task !== key))
          throw Error("Wrong " + status + " count or order after " + stage);
        if (run.pageSize) {
          const n = pages(status), page = n ? current[status] : 0;
          for (const el of [section, control(section, "previous"), control(section, "next")])
            if (el.dataset.page !== String(page) || el.dataset.pages !== String(n))
              throw Error("Wrong " + status + " page metadata after " + stage);
        }
      }
      const attached = count();
      if (traverse) {
        if (attached > elements.mounted) throw Error("DOM grew during traversal");
        run.traversal_peak = Math.max(run.traversal_peak, attached);
      } else {
        elements[stage] = attached;
      }
    }
    const time = (name, action) => {
      const start = performance.now();
      action();
      const height = host.offsetHeight;
      const elapsed = performance.now() - start;
      if (!height) throw Error("Missing layout during " + name);
      if (iteration >= 0) run.samples_ms[name].push(+elapsed.toFixed(3));
    };
    async function advance(status) {
      const next = control(lane(status), "next");
      time("next", () => next.click());
      current[status]++;
      await Promise.resolve();
      check("next");
      checkFocus(control(lane(status), "edit"));
    }
    let board;
    void host.offsetHeight;
    time("mount", () => { board = mountTasks(host, options); });
    check("mounted");
    if (traverse) {
      run.pages_checked = {};
      for (const status of statuses) {
        while (current[status] < pages(status)) await advance(status);
        run.pages_checked[status] = pages(status);
      }
      elements.last_page = count();
    } else {
      const edit = control(target(), "edit");
      const rect = edit.getBoundingClientRect();
      if (!rect.width || !rect.height || rect.top < 0 || rect.bottom > innerHeight)
        throw Error("Initial target outside viewport");
      time("edit", () => {
        edit.click();
        const input = host.querySelector("input");
        input.value = "Revised task";
        input.dispatchEvent(new Event("input", {bubbles: true}));
        control(host, "save").click();
      });
      check("edited");
      checkFocus(control(target(), "edit"));
      if (document.activeElement.textContent !== "Revised task") throw Error("Edit failed");
      const move = control(target(), "move");
      time("move", () => {
        move.value = "doing";
        move.dispatchEvent(new Event("change", {bubbles: true}));
      });
      keys.doing.push(keys.todo.shift());
      current.doing = pages("doing");
      check("moved");
      checkFocus(control(target(), "move"));
      if (document.activeElement.value !== "doing") throw Error("Move failed");
      const remove = control(target(), "delete");
      time("delete", () => remove.click());
      keys.doing.pop();
      current.doing = Math.max(1, pages("doing"));
      check("deleted");
      const undo = control(host, "undo");
      checkFocus(undo);
      time("undo", () => undo.click());
      keys.doing.push("t-0");
      current.doing = pages("doing");
      check("restored");
      checkFocus(control(target(), "edit"));
      if (document.activeElement.textContent !== "Revised task") throw Error("Undo lost edit");
      if (run.pageSize && pages("todo") > 1) await advance("todo");
    }
    board.destroy();
    await Promise.resolve();
    elements.destroyed = count();
    if (host.hasChildNodes() || elements.destroyed !== elements.baseline)
      throw Error("Attached elements retained after destroy");
    await new Promise(resolve => setTimeout(resolve, 0));
  }
  await document.fonts.ready;
  for (let i = -warmups; i < samples; i++)
    for (const run of i % 2 ? [paged, full] : [full, paged]) await trial(run, i);
  paged.traversal_peak = 0;
  await trial(paged, -1, true);
  return [full, paged];
}"""


def measure(browser, port, rows, distribution):
    page = browser.new_page(viewport=VIEWPORT)
    try:
        page.goto(f"http://127.0.0.1:{port}/layout.html")
        page.set_content('<!doctype html><body class="gk"><div id="host"></div></body>')
        for name in ("kit.css", "tasks.css"):
            page.add_style_tag(url=f"/{name}")
        pair = page.evaluate(WORK, {"rows": rows, "distribution": distribution, **WORKLOAD})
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
    sizes = {name: (KIT / name).stat().st_size for name in ("tasks.js", "tasks.css")}
    handler = partial(Handler, directory=str(KIT))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            results = []
            for rows in (9, 90, 360, 900):
                results.extend(measure(browser, server.server_port, rows, "balanced"))
            results.extend(measure(browser, server.server_port, 900, "skewed"))
            print(json.dumps({
                "platform": platform.platform(), "chromium": browser.version,
                "viewport": VIEWPORT, **WORKLOAD, "raw_bytes": sizes,
                "scope": "Headless Chromium alternating default (pageSize omitted) and six "
                         "cards per column. Equal counts or all To do (skewed). Mount, edit "
                         "first To do (click, one input event, save), move to In progress "
                         "(one change event), delete and undo. Time first To do Next after "
                         "undo where available. Paging defers off-page rendering. Separately "
                         "traverse every page once from a fresh mount. Body descendant counts "
                         "include host. traversal_peak samples attached elements after mount "
                         "and each step, excluding detached nodes and heap. Timings include "
                         "forced layout and exclude imports, fixture creation, checks, deferred "
                         "observers and presentation. Nearest-rank p95. Bytes exclude shared dependencies.",
                "results": results,
            }, indent=2))
            browser.close()
        finally:
            server.shutdown()


if __name__ == "__main__":
    main()
