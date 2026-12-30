"""Compare paged task mutations with the original reveal implementation."""
from functools import partial
import hashlib
from http.server import ThreadingHTTPServer
import json
import math
from pathlib import Path
import platform
import shutil
import statistics
import subprocess
import tempfile
import threading

from playwright.sync_api import sync_playwright

from bench_tasks import Handler, KIT, VIEWPORT


BASE = "a1a222f"
WORKLOAD = dict(rows=1_000_000, pageSize=6, warmups=3, samples=30)

SETUP = """async ({rows, pageSize}) => {
  const {mountTasks} = await import("./tasks.js");
  const host = document.querySelector("#host");
  const board = mountTasks(host, {id: "bench", pageSize,
    tasks: Array.from({length: rows}, (_, i) => ({
      key: "t-" + i, title: "Task " + i, status: "todo"
    }))
  });
  const last = rows - 1;
  const boundary = last - last % pageSize;
  const tail = Array.from({length: rows - boundary}, (_, i) => boundary + i);
  const first = Array.from({length: pageSize}, (_, i) => i);
  const control = (action, index) => host.querySelector('[data-gpui-id="bench:' + action +
    (index === undefined ? "" : ":t-" + index) + '"]');
  const undo = control("undo");
  function check(todo, action, index, {moved = false, deleted = false, page = boundary / pageSize + 1} = {}) {
    const focus = control(action, index);
    if (!focus || document.activeElement !== focus ||
        (action === "edit" && focus.textContent !== "Task " + index))
      throw Error("Incorrect focus after " + action + " " + index);
    for (const [status, order, count, expectedPage] of [
      ["todo", todo, rows - Number(deleted) - Number(moved), page],
      ["doing", moved ? [last] : [], Number(moved), Number(moved)]
    ]) {
      const lane = host.querySelector('section[data-column="' + status + '"]');
      const cards = lane.querySelectorAll("li[data-task]");
      if (Number(lane.dataset.page) !== expectedPage || Number(lane.dataset.pages) !== Math.ceil(count / pageSize) ||
          Number(lane.querySelector("span").textContent) !== count || cards.length !== order.length ||
          order.some((i, n) => cards[n].dataset.task !== "t-" + i || control("move", i).value !== status))
        throw Error("Incorrect order or counts in " + status + " after " + action);
    }
  }
  function reveal(i) {
    if (board.reveal("t-" + i) !== true) throw Error("Cannot reveal task " + i);
  }
  await document.fonts.ready;
  window.trial = async () => {
    const times = {};
    async function time(name, action) {
      await Promise.resolve();
      void host.offsetHeight;
      const start = performance.now();
      action();
      const height = host.offsetHeight;
      times[name] = +(performance.now() - start).toFixed(3);
      if (!height) throw Error("Missing layout");
    }
    reveal(boundary);
    check(tail, "edit", boundary);
    const move = control("move", last);
    async function change(name, status) {
      const event = new Event("change", {bubbles: true});
      move.value = status;
      await time(name, () => move.dispatchEvent(event));
    }
    await change("move", "doing");
    check(tail.slice(0, -1), "move", last, {moved: true});
    await change("return", "todo");
    check(tail, "move", last);
    const remove = control("delete", last - 1);
    await time("delete", () => remove.click());
    check(tail.filter(i => i !== last - 1), "undo", undefined, {deleted: true});
    await time("undo", () => undo.click());
    check(tail, "edit", last - 1);

    // Seed a known slot, then force that unseen task across a page boundary.
    reveal(boundary);
    reveal(0);
    check(first, "edit", 0, {page: 1});
    control("delete", 0).click();
    check(first.map(i => i + 1), "undo", undefined, {deleted: true, page: 1});
    await time("shifted_reveal", () => reveal(boundary));
    check(first.map(i => boundary - pageSize + 1 + i), "edit", boundary,
          {deleted: true, page: boundary / pageSize});
    undo.click();
    check(first, "edit", 0, {page: 1});
    reveal(boundary);
    check(tail, "edit", boundary);
    return times;
  };
}"""


def prepare(browser, port, root, version):
    directory = root / version
    directory.mkdir()
    for name in ("tasks.js", "agent.js", "kit.css", "tasks.css"):
        if version == "before":
            data = subprocess.check_output(["git", "show", f"{BASE}:ui-kit/{name}"], cwd=KIT.parent)
        else:
            data = (KIT / name).read_bytes()
        (directory / name).write_bytes(data)
    (directory / "index.html").write_text(
        '<!doctype html><link rel="stylesheet" href="kit.css"><link rel="stylesheet" href="tasks.css">'
        '<body class="gk"><div id="host"></div></body>')
    page = browser.new_page(viewport=VIEWPORT)
    page.goto(f"http://127.0.0.1:{port}/{root.name}/{version}/")
    page.evaluate(SETUP, WORKLOAD)
    return page


def compare(browser, port, root, order):
    pages = {v: prepare(browser, port, root, v) for v in order}
    results = {}
    for version in pages:
        data = (root / version / "tasks.js").read_bytes()
        results[version] = dict(tasks_js_sha256=hashlib.sha256(data).hexdigest(),
                                tasks_js_bytes=len(data), samples_ms={})
    for i in range(-WORKLOAD["warmups"], WORKLOAD["samples"]):
        for version in reversed(pages) if i % 2 else pages:
            times = pages[version].evaluate("() => window.trial()")
            if i >= 0:
                for name, elapsed in times.items():
                    results[version]["samples_ms"].setdefault(name, []).append(elapsed)
    for result in results.values():
        result["summary_ms"] = summary(result["samples_ms"])
    return results


def summary(samples):
    return {mode: {"median": round(statistics.median(values), 3),
                   "p95": sorted(values)[math.ceil(0.95 * len(values)) - 1]}
            for mode, values in samples.items()}


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp, sync_playwright() as pw:
        handler = partial(Handler, directory=tmp)
        with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server:
            threading.Thread(target=server.serve_forever, daemon=True).start()
            try:
                results = {}
                for run in range(4):
                    browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
                    folder = Path(tmp) / str(run)
                    folder.mkdir()
                    order = ("after", "before") if run % 2 else ("before", "after")
                    pair = compare(browser, server.server_port, folder, order)
                    chromium = browser.version
                    browser.close()
                    for version, value in pair.items():
                        entry = results.setdefault(version, dict(tasks_js_sha256=value["tasks_js_sha256"],
                            tasks_js_bytes=value["tasks_js_bytes"], samples_ms={}, sessions=[]))
                        entry["sessions"].append(value["summary_ms"])
                        for name, values in value["samples_ms"].items():
                            entry["samples_ms"].setdefault(name, []).extend(values)
                for entry in results.values():
                    entry["summary_ms"] = summary(entry["samples_ms"])
                print(json.dumps({
                    "platform": platform.platform(), "chromium": chromium, "sessions": 4,
                    "viewport": VIEWPORT, "baseline": BASE, **WORKLOAD,
                    "scope": "Headless Chromium, 4 fresh sessions alternating launch order. Alternate build order per round, one mounted "
                             "board per build. All To do. Move t-999999 to In progress then back. "
                             "Delete t-999998 and undo. Reveal t-999996 after deleting t-0, crossing "
                             "one page boundary. Restore first task and revisit tail each round. "
                             "Time synchronous change dispatch, click or reveal through forced layout. "
                             "Exclude setup, reset, validation, deferred observers and paint. Nearest-rank p95.",
                    "results": results,
                }, indent=2))
            finally:
                server.shutdown()
