"""Run python3 scripts/bench_invitations.py against the source ui-kit with Chromium."""
import gzip
import json
import platform
import shutil
import threading
from functools import partial
from http.server import ThreadingHTTPServer

from playwright.sync_api import sync_playwright

from bench_app_shell import Handler, KIT, VIEWPORT

STYLES = ("kit.css", "shell.css", "invitations.css")
MODULES = ("agent.js", "shell.js", "invitations.js")
WORKLOAD = {"rows": 10, "warmup_blocks": 2, "blocks": 20, "cycles_per_block": 50, "remounts": 100}

WORK = """async ({rows, warmup_blocks, blocks, cycles_per_block, remounts}) => {
  const {mountInvitations} = await import("./invitations.js");
  const host = document.querySelector("#host");
  const count = () => document.body.querySelectorAll("*").length;
  const baseline = count();
  function mount() {
    const invitations = mountInvitations(host);
    const {root} = invitations;
    const part = (node, key) => node.querySelector(`[data-gpui-part="${key}"]`);
    const list = () => [...root.querySelectorAll('[data-gpui-part="row"]')];
    const add = part(root, "add");
    if (list().length !== 1) throw Error("Unexpected initial row count");
    for (let i = 1; i < rows; i++) add.click();
    if (list().length !== rows || root.offsetWidth <= 0) throw Error("Setup failed");
    const middle = Math.floor(rows / 2);
    function snapshot(row) {
      const controls = ["email", "role", "remove"].map(key => {
        const node = part(row, key);
        const id = node.dataset.gpuiId;
        if (!id) throw Error("Missing control ID");
        return {node, id};
      });
      return {row, controls};
    }
    function check(survivors, expected) {
      const current = list();
      if (root.offsetWidth <= 0 || current.length !== expected)
        throw Error("Row count or layout failed");
      survivors.forEach(({row, controls}, i) => {
        if (current[i] !== row || controls.some(({node, id}) =>
          !row.contains(node) || node.dataset.gpuiId !== id))
          throw Error("Surviving row or control identity changed");
      });
      return current;
    }
    return {
      cycle() {
        const survivors = list().map(snapshot);
        const [removed] = survivors.splice(middle, 1);
        part(removed.row, "remove").click();
        check(survivors, rows - 1);
        add.click();
        const appended = snapshot(check(survivors, rows).at(-1));
        if (removed.row.isConnected || appended.controls.some(({id}, i) =>
          id === removed.controls[i].id)) throw Error("Removed row or ID reused");
      },
      destroy() {
        invitations.destroy();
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
                "scope": "Headless desktop. Each cycle clicks Remove at zero-based index "
                         "floor(rows/2), then Add, forcing layout and checking surviving "
                         "row and control identity after each click. Includes checks, "
                         "excludes presentation, deferred observers and text entry. "
                         "Counts cover attached body descendants only, excluding heap "
                         "and detached nodes.",
                "module_bytes": sizes, **result,
            }, indent=2))
            browser.close()
        finally:
            server.shutdown()


if __name__ == "__main__":
    main()
