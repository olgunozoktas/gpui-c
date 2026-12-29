"""Compare an immediate paged inbox source with prebuilt local snapshots."""
import json
import platform
import shutil
import statistics
import threading
from functools import partial
from http.server import ThreadingHTTPServer

from playwright.sync_api import sync_playwright

from bench_app_shell import Handler, KIT, VIEWPORT
from verify_kit import verify

PAGE_SIZE = 10
WARMUPS = 3
ROUNDS = 16
WORK = """async ({size, pageSize, warmups, rounds}) => {
  const {mountInbox} = await import("./inbox.js");
  const host = document.querySelector(".gk");
  const item = i => ({
    key:"item-" + i, title:"Review " + i, detail:"Project activity", read:false
  });
  const items = size <= 100000 ? Array.from({length:size}, (_, i) => item(i)) : null;
  const samples = {mount:[], next:[], localMount:items && [], localNext:items && []};
  let nodes, generated;

  async function run(local, round) {
    let app, requests = 0, produced = 0;
    async function source({filter, page, pageSize:limit, signal, change}) {
      if (filter !== "all" || page !== ++requests || limit !== pageSize ||
          signal.aborted || change != null) throw Error("Unexpected request");
      return {total:size, unread:size, items:Array.from({length:limit}, (_, i) => {
        ++produced;
        return item((page - 1) * limit + i);
      })};
    }
    const options = {id:"demo", pageSize, ...(local ? {items} : {source})};
    async function measure(name, page, action) {
      void host.offsetHeight;
      const start = performance.now();
      action();
      const {root} = app;
      // This fixture resolves immediately. Bound the wait so errors cannot hang a run.
      for (let i = 0; i < 32; ++i) {
        await Promise.resolve();
        const state = JSON.parse(root.dataset.gpuiState);
        if (state.page === page && (local || state.phase === "ready")) break;
      }
      if (host.offsetHeight <= 0) throw Error("Missing layout");
      const elapsed = performance.now() - start;
      const state = JSON.parse(root.dataset.gpuiState);
      const rows = [...root.querySelectorAll("li button")];
      if ((!local && (state.phase !== "ready" || requests !== page || produced !== page * pageSize)) ||
          state.page !== page || state.pages !== Math.ceil(size / pageSize) ||
          state.filter !== "all" || state.total !== size || state.unread !== size ||
          root.querySelectorAll("li").length !== pageSize || rows.length !== pageSize ||
          rows.some((row, i) => {
            const key = "item-" + ((page - 1) * pageSize + i);
            return row.dataset.item !== key || row.dataset.gpuiId !== "demo:toggle:" + key ||
              row.getAttribute("aria-pressed") !== "false";
          })) throw Error(name + " unexpected page " + JSON.stringify(state));
      if (!local) {
        const count = root.querySelectorAll("*").length;
        if (nodes !== undefined && nodes !== count) throw Error("Source DOM grew");
        nodes = count;
        generated = produced;
      }
      if (round >= 0) samples[name].push(elapsed);
    }
    await measure(local ? "localMount" : "mount", 1, () => { app = mountInbox(host, options); });
    const next = app.root.querySelector('[data-gpui-action="next"]');
    await measure(local ? "localNext" : "next", 2, () => next.click());
    app.destroy();
    if (host.firstChild) throw Error("Teardown");
  }

  for (let round = -warmups; round < rounds; ++round) {
    if (items && round % 2) await run(true, round);
    await run(false, round);
    if (items && !(round % 2)) await run(true, round);
  }
  return {size, nodes, generated, samples};
}"""


class IsolatedHandler(Handler):
    def end_headers(self):
        # Enable higher resolution performance.now() for short page changes.
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        super().end_headers()


def main():
    hashes = verify()
    handler = partial(IsolatedHandler, directory=str(KIT))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        page = browser.new_page(viewport=VIEWPORT)
        errors = []
        page.on("pageerror", lambda error: errors.append(error))
        page.goto(f"http://127.0.0.1:{server.server_port}/layout.html")
        page.set_content('<!doctype html><main class="gk" style="width:760px"></main>')
        for name in ("kit.css", "inbox.css"):
            page.add_style_tag(url="/" + name)
        cases = []
        for size in (1000, 100000, 1000000):
            case = page.evaluate(WORK, dict(size=size, pageSize=PAGE_SIZE,
                                            warmups=WARMUPS, rounds=ROUNDS))
            if errors:
                raise errors[0]
            case["median_ms"] = {key: statistics.median(values) if values else None
                                 for key, values in case["samples"].items()}
            cases.append(case)
        if len({case["nodes"] for case in cases}) != 1:
            raise AssertionError("Source DOM varies with logical size")
        print(json.dumps(dict(
            chromium=browser.version, platform=platform.platform(), viewport=VIEWPORT,
            page_size=PAGE_SIZE, warmups=WARMUPS, rounds=ROUNDS,
            scope="All unread. Fresh mounts, source first on even rounds. Milliseconds to "
                  "ready including immediate source generation, microtask checks and forced "
                  "layout. Excludes local fixture generation, network, teardown and paint. "
                  "Local comparison through 100000 only. Nodes count source root descendants. "
                  "Generated counts source records per mount plus one Next click.",
            hashes={key: hashes[key] for key in ("agent.js", "kit.css", "inbox.js", "inbox.css")},
            cases=cases), indent=2))
        browser.close()
        server.shutdown()


if __name__ == "__main__":
    main()
