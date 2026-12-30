"""Measure source-filter click through forced layout on a warm Linux guide."""
from functools import partial
from http.server import ThreadingHTTPServer
import json
import shutil
import statistics
import threading

from playwright.sync_api import sync_playwright

from test_platform_guides import Handler, SITE


def sample(browser, base, width):
    page = browser.new_page(viewport={"width": width, "height": 900}, reduced_motion="reduce")
    page.goto(base + "platforms/linux/#components")
    page.locator("#native-filter").wait_for()
    page.locator("#components img").evaluate_all('imgs => Promise.all(imgs.map(img => { img.loading = "eager"; return img.decode() }))')
    result = page.evaluate("""async () => {
      const root = document.querySelector("#components");
      const buttons = [...root.querySelectorAll("[data-native-source-filter]")];
      const links = [...root.querySelectorAll("[data-native-id]")];
      const wasm = links.filter(link => link.dataset.nativeSource === "wasm").length;
      const sizes = [links.length, wasm, links.length - wasm];
      if (buttons.length !== 3 || sizes.some(n => n === 0)) throw Error("inventory");
      const {inspectControl} = await import("../../ui-kit/agent.js");
      const read = el => inspectControl(root, el, el.dataset.gpuiId, "click", {bounds:true});
      const zoom = root.querySelector("[data-native-zoom]");
      zoom.click();
      if (!document.querySelector("#native-viewer:modal") || buttons.some(read)) throw Error("modal");
      document.querySelector("[data-viewer-close]").click();
      await new Promise(done => requestAnimationFrame(done));
      const samples = [];
      for (let i = 0; i < 36; i++) {
        const block = [];
        for (const index of [1, 2, 0]) {
          const button = buttons[index];
          const start = performance.now();
          button.click();
          const height = root.offsetHeight;
          block.push(performance.now() - start);
          const state = read(button);
          if (!height || !state?.pressed || state.bounds.height < 44 ||
              links.filter(a => !a.hidden).length !== sizes[index]) throw Error("filter");
        }
        if (i >= 5) samples.push(block);
        await new Promise(done => requestAnimationFrame(done));
      }
      return {sizes:[sizes[1], sizes[2], sizes[0]], samples};
    }""")
    page.close()
    return dict(width=width, **result, median_ms=list(map(statistics.median, zip(*result["samples"]))))


if __name__ == "__main__":
    handler = partial(Handler, directory=str(SITE))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = p.chromium.launch(executable_path=shutil.which("chromium"))
        base = f"http://127.0.0.1:{server.server_port}/"
        print(json.dumps(dict(chromium=browser.version, order=["wasm", "native", "all"],
                              runs=[sample(browser, base, width) for width in (320, 1360)])))
        browser.close()
        server.shutdown()
