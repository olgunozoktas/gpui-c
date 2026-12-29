"""Measure inbox operations with a fixed ten-row page in Chromium."""
import json
import shutil
import statistics
import threading
from functools import partial
from http.server import ThreadingHTTPServer

from playwright.sync_api import sync_playwright

from bench_app_shell import Handler, KIT
from verify_kit import verify

WORK = """async size => {
  const {mountInbox} = await import("./inbox.js");
  const host = document.querySelector(".gk");
  const items = Array.from({length:size}, (_, i) => ({
    key:"item-" + i, title:"Review " + i, detail:"Project activity", read:i % 3 === 1
  }));
  const samples = {mount:[], toggle:[], filter:[], markAll:[]};
  let nodes;
  for (let round = -3; round < 15; ++round) {
    let app;
    function measure(key, action) {
      const start = performance.now();
      action();
      if (host.offsetHeight <= 0) throw Error("No layout");
      const ms = performance.now() - start;
      if (round >= 0) samples[key].push(ms);
    }
    measure("mount", () => { app = mountInbox(host, {items, pageSize:10}); });
    const {root} = app;
    const state = () => JSON.parse(root.dataset.gpuiState);
    const button = key => root.querySelector('[data-gpui-action="' + key + '"]');
    nodes = root.querySelectorAll("*").length;
    const first = button("toggle");
    if (root.querySelectorAll("li").length !== 10 || state().total !== size)
      throw Error("Unexpected page");
    await Promise.resolve();
    measure("toggle", () => first.click());
    if (first.getAttribute("aria-pressed") !== "true" || !first.isConnected) throw Error("Toggle");
    const unread = button("unread");
    await Promise.resolve();
    measure("filter", () => unread.click());
    if (state().filter !== "unread" || root.querySelectorAll("li").length > 10 ||
        button("toggle").dataset.item !== "item-2") throw Error("Filter");
    const mark = button("mark-all");
    await Promise.resolve();
    measure("markAll", () => mark.click());
    if (state().unread || state().page || root.querySelector("li")) throw Error("Mark all");
    app.destroy();
    if (host.firstChild) throw Error("Teardown");
    await Promise.resolve();
  }
  return {size, nodes, samples};
}"""


def main():
    hashes = verify()
    with ThreadingHTTPServer(("127.0.0.1", 0), partial(Handler, directory=str(KIT))) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        page = browser.new_page(viewport={"width": 1360, "height": 900})
        page.goto(f"http://127.0.0.1:{server.server_port}/layout.html")
        page.set_content('<!doctype html><main class="gk" style="width:760px"></main>')
        for name in ("kit.css", "inbox.css"):
            page.add_style_tag(url="/" + name)
        cases = []
        for size in (10, 1000, 100000):
            case = page.evaluate(WORK, size)
            case["median_ms"] = {key: statistics.median(values) for key, values in case["samples"].items()}
            cases.append(case)
        print(json.dumps(dict(chromium=browser.version, page_size=10, warmups=3, rounds=15,
                              scope="Synthetic local notifications. Includes forced layout, excludes data generation, deferred observers and presentation.",
                              hashes={key:hashes[key] for key in ("agent.js", "kit.css", "inbox.js", "inbox.css")},
                              cases=cases), indent=2))
        browser.close()
        server.shutdown()


if __name__ == "__main__":
    main()
