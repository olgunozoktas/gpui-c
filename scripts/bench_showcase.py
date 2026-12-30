"""Compare Showcase frame work on a local build and a prior published site."""
import argparse
import json
import shutil
import threading
from http.server import ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import sync_playwright
from serve_static import make_handler


def sample(browser, site, variant):
    class Handler(make_handler(str(site), "/gpui-c/")):
        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        page = browser.new_page()
        page.goto(f"http://127.0.0.1:{server.server_port}/gpui-c/showcase/?variant={variant}")
        page.wait_for_function("() => window.__gpuiDocs?.instance")
        result = page.evaluate("""() => {
          const {instance: i, runtime} = window.__gpuiDocs;
          const tab = document.querySelector('[data-scene-tab="2"]');
          const sb = document.querySelector('[data-action-id="2"],[data-scene-action="2"]');
          const out = {variant:runtime.meta.variant, repeatRedraws:0, hiddenRedraws:0,
                       frameHashes:0, frameCount:0};
          const ex = i.ex;
          i.ex = Object.create(ex, {gpui_web_fb_hash_lo:{value(handle) {
            out.frameHashes++;
            return ex.gpui_web_fb_hash_lo(handle);
          }}});
          let now = performance.now();
          const step = () => i.stepNow(now += 16);
          tab.click();
          step();
          if (i.sceneId !== 2) throw Error("editor unavailable");
          const hash = () => ex.gpui_web_fb_hash_lo(i.handle) >>> 0;
          out.hash = hash();
          for (let n=0; n<20; ++n) {
            tab.click();
            out.repeatRedraws += step() & 1;
          }
          sb.click();
          for (let n=0; n<120; ++n) {
            const rc = step();
            out.hiddenRedraws += rc & 1;
            if (hash() !== out.hash || rc < 0 || n === 119) throw Error("unexpected frame");
            if (!(rc & 2)) break;
          }
          out.frameHashes = 0;
          for (let n=0; n<40; ++n) {
            i.setPropI32(1, n % 2);
            out.frameCount += step() & 1;
          }
          if (hash() !== out.hash) throw Error("editor pixels changed");
          return out;
        }""")
        page.close()
        server.shutdown()
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    args = parser.parse_args()
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        report = dict(chromium=browser.version)
        for variant in ("scalar", "auto"):
            rows = report[variant] = {}
            for key in ("before", "after"):
                rows[key] = [sample(browser, getattr(args, key), variant) for _ in range(3)]
            assert len({r["hash"] for runs in rows.values() for r in runs}) == 1
        browser.close()
        print(json.dumps(report, indent=2))
