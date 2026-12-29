"""Run python3 scripts/bench_settings.py against the source ui-kit with Chromium."""
import gzip
import json
import platform
import shutil
import threading
from functools import partial
from http.server import ThreadingHTTPServer

from playwright.sync_api import sync_playwright

from bench_app_shell import Handler, KIT, VIEWPORT

STYLES = ("kit.css", "shell.css", "settings.css")
MODULES = ("agent.js", "shell.js", "settings.js")
WORKLOAD = {"warmup_blocks": 2, "blocks": 20, "cycles_per_block": 50, "remounts": 100}

WORK = """async ({warmup_blocks, blocks, cycles_per_block, remounts}) => {
  const {mountSettings} = await import("./settings.js");
  const host = document.querySelector("#host");
  const count = () => document.body.querySelectorAll("*").length;
  const baseline = count();
  function mount() {
    const settings = mountSettings(host);
    const {root} = settings;
    const name = root.querySelector('input[data-gpui-part="name"]');
    const discard = root.querySelector('button[data-gpui-part="discard"]');
    const original = name.value;
    const draft = original === "Studio" ? "Workspace" : "Studio";
    return {
      cycle() {
        name.value = draft;
        name.dispatchEvent(new Event("input", {bubbles:true}));
        if (name.value !== draft || discard.disabled || root.offsetWidth <= 0)
          throw Error("Edit or layout failed");
        discard.click();
        if (name.value !== original || root.offsetWidth <= 0)
          throw Error("Discard or layout failed");
      },
      destroy() {
        settings.destroy();
        if (root.isConnected || host.hasChildNodes() || count() !== baseline)
          throw Error("Retained DOM after teardown");
      }
    };
  }
  const form = mount();
  await document.fonts.ready;
  await new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve)));
  const mounted = count();
  const block_means_us = [];
  for (let block = -warmup_blocks; block < blocks; block++) {
    const start = performance.now();
    for (let i = 0; i < cycles_per_block; i++) form.cycle();
    const elapsed = performance.now() - start;
    if (block >= 0) block_means_us.push(1000 * elapsed / cycles_per_block);
    await Promise.resolve();
  }
  form.destroy();
  for (let i = 0; i < remounts; i++) {
    const next = mount();
    if (count() !== mounted) throw Error("Unexpected remount size");
    next.cycle();
    next.destroy();
  }
  return {block_means_us, body_descendant_elements:{baseline, mounted, after_remounts:count()}};
}"""


def main():
    sizes = {}
    for name in MODULES + STYLES:
        data = (KIT / name).read_bytes()
        sizes[name] = {"raw": len(data), "gzip_9": len(gzip.compress(data, mtime=0))}
    handler = partial(Handler, directory=str(KIT))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            page = browser.new_page(viewport=VIEWPORT)
            page.goto(f"http://127.0.0.1:{server.server_port}/layout.html")
            page.set_content('<!doctype html><body class="gk"><div id="host"></div></body>')
            for name in STYLES:
                page.add_style_tag(url=f"/{name}")
            result = page.evaluate(WORK, WORKLOAD)
            print(json.dumps({
                "platform": platform.platform(), "chromium": browser.version,
                "viewport": VIEWPORT, **WORKLOAD,
                "scope": "Headless desktop. Each cycle changes the name, dispatches input, "
                         "forces layout, clicks Discard and forces layout again. Excludes "
                         "save, presentation and deferred observers. Remount counts track "
                         "attached elements only, excluding heap and detached nodes.",
                "module_bytes": sizes, **result,
            }, indent=2))
            browser.close()
        finally:
            server.shutdown()


if __name__ == "__main__":
    main()
