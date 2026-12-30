"""Measure focus churn, DOM mutations and layout during paged task moves."""
from functools import partial
import hashlib
from http.server import ThreadingHTTPServer
import json
from pathlib import Path
import platform
import shutil
import subprocess
import tempfile
import threading

from playwright.sync_api import sync_playwright

from bench_task_mutation import Handler, KIT, VIEWPORT, summary


BASE = "159d558"
WORKLOAD = dict(rows=5, pageSize=6, sessions=4, warmups=5, samples=30)

SETUP = """async ({rows, pageSize}) => {
  const {mountTasks} = await import("./tasks.js");
  const host = document.querySelector("#host");
  const tasks = Array.from({length: rows}, (_, i) => ({
    key: "t-" + i, title: "Task " + i, status: "todo"
  }));
  const board = mountTasks(host, {id: "bench", pageSize, tasks});
  const key = tasks.at(-1).key;
  const id = "bench:move:" + key;
  const card = host.querySelector('li[data-task="' + key + '"]');
  const move = card.querySelector("select");
  let blur = 0, focus = 0;
  move.addEventListener("blur", () => blur++);
  move.addEventListener("focus", () => focus++);
  const observer = new MutationObserver(() => {});
  observer.observe(host, {subtree:true, attributes:true, childList:true, characterData:true});

  function check(status) {
    if (document.activeElement !== move || !board.inspect(id)?.focused ||
        move.value !== status || move.parentElement !== card ||
        host.querySelector('section[data-column="' + status + '"] li[data-task="' + key + '"]') !== card)
      throw Error("Lost focus, card identity or destination");
    for (const name of ["todo", "doing", "done"]) {
      const lane = host.querySelector('section[data-column="' + name + '"]');
      const cards = lane.querySelectorAll("li[data-task]");
      const expected = tasks.filter(t => (t.key === key ? status : "todo") === name);
      if (Number(lane.dataset.page) !== Number(expected.length > 0) ||
          Number(lane.querySelector("span").textContent) !== expected.length ||
          cards.length !== expected.length || expected.some((t, i) => cards[i].dataset.task !== t.key))
        throw Error("Incorrect lane count, page or order");
    }
  }
  async function change(status) {
    move.value = status;
    const event = new Event("change", {bubbles:true});
    void host.offsetHeight;
    observer.takeRecords();
    blur = focus = 0;
    const start = performance.now();
    move.dispatchEvent(event);
    const height = host.offsetHeight;
    const elapsed = performance.now() - start;
    const sample = {ms:+elapsed.toFixed(3), blur, focus, mutations:observer.takeRecords().length};
    if (!height) throw Error("Missing layout");
    check(status);
    await Promise.resolve();
    return sample;
  }
  await document.fonts.ready;
  window.trial = async () => {
    move.focus();
    check("todo");
    return {move:await change("doing"), return:await change("todo")};
  };
}"""


def prepare(root, version):
    directory = root / version
    directory.mkdir()
    hashes = {}
    for name in ("tasks.js", "agent.js", "kit.css", "tasks.css"):
        if version == "before":
            data = subprocess.check_output(["git", "show", f"{BASE}:ui-kit/{name}"], cwd=KIT.parent)
        else:
            data = (KIT / name).read_bytes()
        (directory / name).write_bytes(data)
        hashes[name] = hashlib.sha256(data).hexdigest()
    (directory / "index.html").write_text(
        '<!doctype html><link rel="stylesheet" href="kit.css"><link rel="stylesheet" href="tasks.css">'
        '<body class="gk"><div id="host"></div></body>')
    return dict(sha256=hashes, tasks_js_bytes=(directory / "tasks.js").stat().st_size,
                samples_ms={}, blur={}, focus={}, mutations={})


def compare(browser, port, order, results):
    pages = {}
    for version in order:
        page = pages[version] = browser.new_page(viewport=VIEWPORT)
        page.goto(f"http://127.0.0.1:{port}/{version}/")
        page.evaluate(SETUP, WORKLOAD)
    for i in range(-WORKLOAD["warmups"], WORKLOAD["samples"]):
        for version in reversed(order) if i % 2 else order:
            page = pages[version]
            page.bring_to_front()
            pair = page.evaluate("() => window.trial()")
            if i >= 0:
                for direction, sample in pair.items():
                    for key, value in sample.items():
                        metric = "samples_ms" if key == "ms" else key
                        results[version][metric].setdefault(direction, []).append(value)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp, sync_playwright() as pw:
        versions = ("before", "after")
        results = {v: prepare(Path(tmp), v) for v in versions}
        handler = partial(Handler, directory=tmp)
        with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server:
            threading.Thread(target=server.serve_forever, daemon=True).start()
            try:
                for run in range(WORKLOAD["sessions"]):
                    browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
                    chromium = browser.version
                    compare(browser, server.server_port, versions[::-1] if run % 2 else versions, results)
                    browser.close()
            finally:
                server.shutdown()
        for result in results.values():
            result["summary_ms"] = summary(result["samples_ms"])
            result["totals"] = {metric: {name: sum(values) for name, values in result[metric].items()}
                                for metric in ("blur", "focus", "mutations")}
        print(json.dumps({
            "platform": platform.platform(), "chromium": chromium, "viewport": VIEWPORT,
            "baseline": BASE, **WORKLOAD,
            "scope": "Headless Chromium. Alternate build launch order per session and trial order per "
                     "round. Move focused t-4 from To do into empty In progress and back. Count select "
                     "blur and focus events and synchronous MutationObserver records under host. "
                     "Time change dispatch through forced layout with instrumentation, excluding "
                     "setup, checks, deferred observers and paint. Samples per session. Nearest-rank p95.",
            "results": results,
        }, separators=(",", ":")))
