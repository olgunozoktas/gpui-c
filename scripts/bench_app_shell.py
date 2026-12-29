"""Run python3 scripts/bench_app_shell.py against the source ui-kit with Chromium."""
import gzip
import json
import platform
import shutil
import threading
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import sync_playwright

KIT = Path(__file__).resolve().parents[1] / "ui-kit"
VIEWPORT = {"width": 1360, "height": 900}
WORKLOAD = {"warmup_blocks": 2, "blocks": 20, "switches_per_block": 50, "remounts": 100}

WORK = """async ({warmup_blocks, blocks, switches_per_block, remounts}) => {
  const {mountAppShell} = await import("./app-shell.js");
  const host = document.querySelector("#host");
  const items = ["Overview", "Projects", "Settings"].map(label => ({key:label.toLowerCase(), label}));
  let changes = 0;
  const mount = () => mountAppShell(host, {
    title:"Workspace", items, active:items[0].key,
    onChange(key) {
      changes++;
      shell.main.textContent = key;
    }
  });
  const count = () => document.body.querySelectorAll("*").length;
  const baseline = count();
  let shell = mount();
  await document.fonts.ready;
  await new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve)));
  const mounted = count();
  const block_means_us = [];
  let switches = 0;
  for (let block = -warmup_blocks; block < blocks; block++) {
    const start = performance.now();
    for (let i = 0; i < switches_per_block; i++) {
      const key = items[++switches % items.length].key;
      if (!shell.select(key) || shell.main.offsetWidth <= 0) throw Error("Switch or layout failed");
    }
    const elapsed = performance.now() - start;
    if (changes !== switches || shell.main.textContent !== items[switches % items.length].key)
      throw Error("Unexpected destination or callback count");
    if (block >= 0) block_means_us.push(1000 * elapsed / switches_per_block);
  }
  shell.destroy();
  if (count() !== baseline || host.hasChildNodes()) throw Error("Initial teardown failed");
  for (let i = 0; i < remounts; i++) {
    shell = mount();
    if (count() !== mounted || !shell.select(items[1].key)) throw Error("Remount failed");
    shell.destroy();
    if (count() !== baseline || host.hasChildNodes()) throw Error("Retained DOM after teardown");
  }
  return {block_means_us, body_descendant_elements:{baseline, mounted, after_remounts:count()}};
}"""


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def measure(browser, port):
    page = browser.new_page(viewport=VIEWPORT)
    page.goto(f"http://127.0.0.1:{port}/layout.html")
    page.set_content('<!doctype html><body class="gk"><div id="host"></div></body>')
    for name in ("kit.css", "app-shell.css"):
        page.add_style_tag(url=f"/{name}")
    return page.evaluate(WORK, WORKLOAD)


def main():
    sizes = {}
    for name in ("app-shell.js", "app-shell.css"):
        data = (KIT / name).read_bytes()
        sizes[name] = {"raw": len(data), "gzip_9": len(gzip.compress(data, mtime=0))}
    handler = partial(Handler, directory=str(KIT))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            result = measure(browser, server.server_port)
            print(json.dumps({
                "platform": platform.platform(), "chromium": browser.version,
                "viewport": VIEWPORT, **WORKLOAD,
                "scope": "Headless desktop. Cycle three destinations via select, replace main text "
                         "and force layout. Excludes presentation and deferred observers. "
                         "Remount counts track attached elements only, excluding heap and detached nodes.",
                "module_bytes": sizes, **result,
            }, indent=2))
            browser.close()
        finally:
            server.shutdown()


if __name__ == "__main__":
    main()
