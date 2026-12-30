"""Compare mount and retained V8 heap with the pre-reveal task module."""
import json
import shutil
import statistics
import subprocess
import tempfile
import threading
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path

from bench_task_setup import KIT, SETUP, VIEWPORT, IsolatedHandler, memory, sync_playwright, verify

BASE = "4f547ac598c4"


def run(folder, baseline=BASE):
    hashes = verify()
    for version in ("base", "after"):
        dest = folder / version
        dest.mkdir()
        for name in ("tasks.js", "agent.js", "kit.css", "tasks.css"):
            data = (KIT / name).read_bytes()
            if version == "base":
                data = subprocess.check_output(["git", "show", f"{baseline}:ui-kit/{name}"], cwd=KIT)
            (dest / name).write_bytes(data)
    (folder / "index.html").write_text('<!doctype html><link rel="stylesheet" href="after/kit.css">'
        '<link rel="stylesheet" href="after/tasks.css"><main class="gk" style="width:760px"></main>')
    handler = partial(IsolatedHandler, directory=str(folder))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            page = browser.new_page(viewport=VIEWPORT)
            page.goto(f"http://127.0.0.1:{server.server_port}/")
            page.evaluate(SETUP, ["base", "after"])
            samples = page.evaluate("""() => {
                fixture(100000, 10);
                const rows = [];
                for (let i = -4; i < 12; i++) {
                    const row = {};
                    for (const v of i % 2 ? ["base","after"] : ["after","base"]) row[v] = measure(v)[2];
                    if (i >= 0) rows.push(row);
                }
                return rows;
            }""")
            result = dict(base=baseline, after_sha256=hashes["tasks.js"], chromium=browser.version,
                          rows=100000, pageSize=10, samples_ms=samples, heap=memory(page, 1),
                          median_ms={k:statistics.median(s[k] for s in samples) for k in samples[0]})
            browser.close()
            return result
        finally:
            server.shutdown()


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", choices=[BASE, "a1a222fca81c"], default=BASE)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        print(json.dumps(run(Path(tmp), args.baseline), indent=2))
