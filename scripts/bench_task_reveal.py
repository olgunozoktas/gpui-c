"""Compare task title focus by key and by sequential page navigation."""
from functools import partial
import hashlib
from http.server import ThreadingHTTPServer
import json
import math
import platform
import shutil
import statistics
import threading

from playwright.sync_api import sync_playwright

from bench_task_pages import Handler, KIT, VIEWPORT, WORKLOAD


WORK = """async ({rows, pageSize, compare, warmups, samples}) => {
  const {mountTasks} = await import("./tasks.js");
  const host = document.querySelector("#host");
  const tasks = Array.from({length: rows}, (_, i) => ({
    key: "t-" + i, title: "Task " + i, status: "todo"
  }));
  const board = mountTasks(host, {id: "bench", tasks, pageSize});
  const lane = host.querySelector('section[data-column="todo"]');
  const next = lane.querySelector('[data-gpui-action="next"]');
  const steps = Math.floor((rows - 1) / pageSize);
  // Next focuses the first title on its destination page.
  const target = compare ? steps * pageSize : rows - 1;
  const key = tasks[target].key;
  const samples_ms = {reveal: []};
  if (compare) samples_ms.next = [];

  function check(index) {
    const title = lane.querySelector('[data-gpui-id="bench:edit:t-' + index + '"]');
    const page = Math.floor(index / pageSize);
    if (!title || document.activeElement !== title || title.textContent !== tasks[index].title ||
        Number(lane.dataset.page) !== page + 1 || Number(lane.dataset.pages) !== steps + 1 ||
        lane.querySelectorAll("li[data-task]").length !== Math.min(pageSize, rows - page * pageSize))
      throw Error("Wrong focus, title or page for task " + index);
  }

  await document.fonts.ready;
  for (let i = -warmups; i < samples; i++) {
    const order = Object.keys(samples_ms);
    if (i % 2) order.reverse();
    for (const mode of order) {
      if (board.reveal("t-0") !== true) throw Error("Cannot reset");
      await Promise.resolve();
      check(0);
      void host.offsetHeight;
      const start = performance.now();
      let ok = true;
      if (mode === "reveal") ok = board.reveal(key);
      else for (let step = 0; step < steps; step++) next.click();
      const height = host.offsetHeight;
      const elapsed = performance.now() - start;
      if (!height || ok !== true) throw Error("Navigation failed");
      await Promise.resolve();
      check(target);
      if (i >= 0) samples_ms[mode].push(+elapsed.toFixed(3));
    }
  }
  board.destroy();
  if (host.hasChildNodes()) throw Error("Board retained after destroy");
  return {rows, pageSize, target: key, target_page: steps + 1,
          next_clicks: compare ? steps : null, samples_ms};
}"""


def measure(browser, port, rows, compare):
    page = browser.new_page(viewport=VIEWPORT)
    try:
        page.goto(f"http://127.0.0.1:{port}/layout.html")
        page.set_content('<!doctype html><body class="gk"><div id="host"></div></body>')
        for name in ("kit.css", "tasks.css"):
            page.add_style_tag(url=f"/{name}")
        result = page.evaluate(WORK, dict(rows=rows, compare=compare, pageSize=6, **WORKLOAD))
    finally:
        page.close()
    result["summary_ms"] = {
        mode: {"median": round(statistics.median(values), 3),
               "p95": sorted(values)[math.ceil(0.95 * len(values)) - 1]}
        for mode, values in result["samples_ms"].items()
    }
    return result


if __name__ == "__main__":
    handler = partial(Handler, directory=str(KIT))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            results = [measure(browser, server.server_port, 600, True),
                       measure(browser, server.server_port, 1_000_000, False)]
            print(json.dumps({
                "platform": platform.platform(), "chromium": browser.version,
                "viewport": VIEWPORT, **WORKLOAD,
                "tasks_js_sha256": hashlib.sha256((KIT / "tasks.js").read_bytes()).hexdigest(),
                "scope": "Headless Chromium, all tasks To do. One mount per size. Reset focus to "
                         "t-0 before each trial. Alternate reveal and synchronous Next clicks to "
                         "the same title at 600 rows. Reveal only at one million. Time navigation "
                         "through forced layout, excluding setup, reset, deferred observers, "
                         "focus and page checks, paint and user input delays. Nearest-rank p95.",
                "results": results,
            }, indent=2))
            browser.close()
        finally:
            server.shutdown()
