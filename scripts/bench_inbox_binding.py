"""Paired Chromium runs against the pinned pre-change agent module."""
import hashlib
import json
import platform
import shutil
import statistics
import subprocess
import tempfile
import threading
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path

from bench_inbox_source import IsolatedHandler, KIT, VIEWPORT, sync_playwright, verify

BASE = "9cc0d9e3bfe3641ead714a4f44a184e2afef4996"
WORK = """async ({size, rounds, warmups}) => {
  const host = document.querySelector(".gk");
  const versions = ["before", "after"];
  const modules = {};
  for (const v of versions) {
    modules[v] = {...await import("./" + v + "/agent.js"), ...await import("./" + v + "/inbox.js")};
  }
  const samples = {next:{before:[], after:[]}, refresh:{before:[], after:[]}};
  async function trial(v, round) {
    const {mountInbox, connectControls} = modules[v];
    let calls = 0;
    const app = mountInbox(host, {id:"bench", pageSize:size, async source({page}) {
      if (++calls !== page) throw Error("Wrong page");
      return {total:100000, unread:100000, items:Array.from({length:size}, (_,i) =>
        ({key:"row-" + ((page-1)*size+i), title:"Review", detail:"Project activity"}))};
    }});
    const {root} = app;
    const binding = connectControls(root);
    async function ready(page) {
      for (let i=0;i<32;i++) {
        await Promise.resolve();
        const s = JSON.parse(root.dataset.gpuiState);
        if (s.phase === "ready" && s.page === page && host.offsetHeight > 0) return;
      }
      throw Error("Inbox did not settle");
    }
    await ready(1);
    const next = root.querySelector('[data-gpui-action="next"]');
    const start = performance.now();
    next.click();
    await ready(2);
    const elapsed = performance.now() - start;
    const rows = [...root.querySelectorAll("li button")];
    if (calls !== 2 || rows.length !== size || rows.some((b,i) =>
      b.dataset.gpuiId !== "bench:toggle:row-" + (size+i) ||
      b.dataset.gpuiState !== '{"disabled":false,"pressed":false}')) throw Error("Metadata mismatch");
    const scan = performance.now();
    for (let i=0;i<20;i++) binding.refresh();
    const refresh = (performance.now() - scan)/20;
    if (round >= 0) {
      samples.next[v].push(elapsed);
      samples.refresh[v].push(refresh);
    }
    app.destroy();
    if (host.firstChild) throw Error("Teardown failed");
  }
  for (let r=-warmups;r<rounds;r++) {
    for (const v of r%2 ? versions.slice().reverse() : versions) await trial(v,r);
  }
  return samples;
}"""


def compare(directory):
    hashes = verify()
    files = ("agent.js", "inbox.js", "inbox.css", "kit.css")
    for version in ("before", "after"):
        target = directory / version
        target.mkdir()
        for name in files:
            data = subprocess.check_output(["git", "show", f"{BASE}:ui-kit/{name}"], cwd=KIT) \
                if version == "before" else (KIT / name).read_bytes()
            if version == "before" and name == "agent.js":
                baseline = hashlib.sha256(data).hexdigest()
            elif hashlib.sha256(data).hexdigest() != hashes[name]:
                raise ValueError(f"Fixture changed: {name}")
            (target / name).write_bytes(data)
    (directory / "index.html").write_text('<!doctype html><link rel="stylesheet" href="after/kit.css">'
        '<link rel="stylesheet" href="after/inbox.css"><main class="gk" style="width:760px"></main>')
    handler = partial(IsolatedHandler, directory=str(directory))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        cases = []
        for session in range(2):
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            page = browser.new_page(viewport=VIEWPORT)
            errors = []
            page.on("pageerror", lambda e: errors.append(e))
            page.goto(f"http://127.0.0.1:{server.server_port}/")
            for size in (10, 50):
                samples = page.evaluate(WORK, dict(size=size, rounds=40, warmups=8))
                if errors:
                    raise errors[0]
                summary = {}
                for metric, pair in samples.items():
                    before, after = pair["before"], pair["after"]
                    summary[metric] = dict(before=statistics.median(before), after=statistics.median(after),
                        paired_delta=statistics.median(a-b for a,b in zip(after, before, strict=True)))
                cases.append(dict(session=session+1, size=size, median_ms=summary, samples=samples))
            browser.close()
        server.shutdown()
    return dict(base=BASE, before_sha256=baseline, hashes={k: hashes[k] for k in files},
                chromium=browser.version, platform=platform.platform(), viewport=VIEWPORT,
                scope="40 pairs per browser after 8 warmups, alternating. Next includes immediate "
                      "host and layout, excludes paint. Refresh averages 20 unchanged synchronous scans.",
                cases=cases)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        print(json.dumps(compare(Path(temp)), indent=2))
