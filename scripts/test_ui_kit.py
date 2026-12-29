"""Check the optional kit with both WASM variants and measure semantic DOM work."""
import json
import shutil
import statistics
import threading
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from playwright.sync_api import sync_playwright, expect

ROOT = Path(__file__).resolve().parents[1]


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def check(browser, url, width, variant):
    page = browser.new_page(viewport={"width":width, "height":950})
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    page.goto(url + "ui-kit/?variant=" + variant)
    page.set_default_timeout(6000)
    host = page.locator("#kit-demo")
    expect(host.locator("canvas")).to_have_attribute("data-gpui-component", "slider")
    host.locator('[data-gpui-key="value"]').press("End")
    expect(page.locator("#kit-state")).to_contain_text('"value": 100')
    host.locator('[data-gpui-action="reset"]').click()
    expect(page.locator("#kit-state")).to_contain_text('"value": 64')
    host.screenshot(path=ROOT / f"build/visual/kit-{width}.png")
    for c in json.loads((ROOT/"docs/catalog.json").read_text())["components"]:
        if not c["browser_capable"]:
            continue
        page.select_option("#kit-scene", str(c["scene_id"]))
        canvas = host.locator("canvas")
        expect(canvas).to_have_attribute("data-gpui-component", c["id"])
        expect(page.locator("#kit-state")).to_contain_text('"id": "' + c["id"] + '"')
        expect(host.locator("[data-gpui-key]")).to_have_count(len(c["props"]))
        assert page.evaluate("document.documentElement.scrollWidth<=innerWidth"), c["id"]
        assert not errors, errors
    print(width, variant, "kit OK", flush=True)
    page.close()


def benchmark(browser, url):
    page = browser.new_page()
    page.goto(url + "ui-kit/")
    page.wait_for_selector("#kit-demo canvas")
    result = page.evaluate("""async () => {
      const {loadGpuiWasmModule} = await import('./../wasm/gpui-c.js');
      const runtime = await loadGpuiWasmModule({baseDir:'../wasm'});
      const root = document.createElement('div');
      document.body.append(root);
      const canvas = document.createElement('canvas');
      const instance = runtime.mountCanvas(canvas, {sceneId:101, width:760, height:320, a11yRoot:root});
      if (root.children.length !== 3) throw Error("checkbox node count");
      const node = root.children[1];
      if (!instance.activate(node.dataset.gpuiId)) throw Error("activation rejected");
      instance.stepNow(performance.now());
      if (root.children[1] !== node || node.getAttribute("aria-checked") === null) throw Error("lost identity");
      const expected = root.innerHTML;
      const values = {keyed:[], rebuild:[]};
      for (let r=-2;r<12;r++) {
        for (const mode of (r%2 ? ["keyed","rebuild"] : ["rebuild","keyed"])) {
          const start = performance.now();
          for (let n=0;n<500;n++) {
            if (mode==="rebuild") { root.replaceChildren(); instance._nodes.clear(); }
            instance._syncA11y();
          }
          const us = (performance.now()-start)*2;
          if (root.innerHTML !== expected) throw Error("unequal output");
          if (r>=0) values[mode].push(us);
        }
      }
      const old = root.children[0];
      instance.selectScene(108);
      old.click();
      instance.stepNow(performance.now());
      if (old.isConnected || instance.activate("99999")) throw Error("stale node");
      instance.destroy();
      if (root.children.length || canvas.hasAttribute("data-gpui-state")) throw Error("cleanup");
      return values;
    }""")
    print(json.dumps({"chromium": browser.version, "iterations":500, "scene":101, "samples_us":result,
                      "median_us":{k:statistics.median(v) for k,v in result.items()}}))
    page.close()


if __name__ == "__main__":
    handler = partial(Handler, directory=str(ROOT / "_site"))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = p.chromium.launch(executable_path=shutil.which("chromium"))
        url = f"http://127.0.0.1:{server.server_port}/"
        check(browser, url, 390, "scalar")
        check(browser, url, 1360, "auto")
        benchmark(browser, url)
        browser.close()
        server.shutdown()
