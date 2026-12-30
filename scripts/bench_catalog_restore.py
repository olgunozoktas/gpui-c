"""Compare two built guides. Pass the baseline site then the candidate site."""
from contextlib import ExitStack
from functools import partial
import hashlib
from http.server import ThreadingHTTPServer
import json
from pathlib import Path
import shutil
import sys
import threading

from playwright.sync_api import sync_playwright

from test_platform_guides import Handler


def visit(browser, url, width, candidate):
    page = browser.new_page(viewport=dict(width=width, height=900), reduced_motion="reduce")
    page.goto(url + "platforms/linux/#components")
    page.locator("#native-filter").wait_for()
    result = page.evaluate("""async candidate => {
      const root = document.querySelector("#components");
      const links = [...root.querySelectorAll("[data-native-id]")];
      const buttons = Object.fromEntries([...root.querySelectorAll("[data-native-source-filter]")]
        .map(b => [b.dataset.nativeSourceFilter, b]));
      const frame = () => new Promise(requestAnimationFrame);
      await document.fonts.ready;
      root.scrollIntoView({behavior:"instant"});
      await frame();
      const start = performance.now();
      await Promise.all([...root.querySelectorAll("img")].map(img => {
        img.loading = "eager";
        return img.decode();
      }));
      const ready = performance.now() - start;
      await frame();
      const rows = [];
      for (let i = 0; i < 16; i++) {
        const pair = [];
        for (const key of ["native", "all"]) {
          const button = buttons[key];
          const a = performance.now();
          button.click();
          const b = performance.now();
          // A non-geometric style read requests a style flush.
          const color = getComputedStyle(root).color;
          const c = performance.now();
          const height = root.offsetHeight;
          const d = performance.now();
          await frame();
          const e = performance.now();
          const group = root.querySelector("section");
          if (!color || !height || button.ariaPressed !== "true" ||
              (key === "native" && (getComputedStyle(group).contentVisibility === "hidden") !== candidate) ||
              links.some(link => {
                const hidden = key === "native" && link.dataset.nativeSource !== key;
                return link.hidden !== hidden || link.parentElement.hidden !== hidden;
              })) throw Error("wrong guide or visibility");
          pair.push([b-a, c-b, d-c, d-a, e-d, height, scrollY]);
        }
        rows.push(pair);
      }
      return {ready, rows};
    }""", candidate)
    page.close()
    return result


def compare(browser, stack, paths):
    urls, hashes = {}, {}
    for tag, path in zip("AB", paths, strict=True):
        body = (path / "platforms/catalog.css").read_bytes()
        hashes[tag] = hashlib.sha256(body).hexdigest()
        handler = partial(Handler, directory=str(path))
        server = stack.enter_context(ThreadingHTTPServer(("127.0.0.1", 0), handler))
        threading.Thread(target=server.serve_forever, daemon=True).start()
        stack.callback(server.shutdown)
        urls[tag] = f"http://127.0.0.1:{server.server_port}/"
    runs = []
    for order in ("AB", "AA", "BA", "BB", "BA", "AB"):
        for width in (320, 1360):
            visits = [visit(browser, urls[tag], width, tag == "B") for tag in order]
            print(order, width, file=sys.stderr, flush=True)
            runs.append(dict(width=width, order=order, visits=visits))
    return dict(chromium=browser.version, css=hashes, rows=["native", "all"],
                columns=["click_ms", "style_read_ms", "layout_read_ms", "total_ms",
                         "next_raf_ms", "height_px", "scroll_y"], runs=runs)


if __name__ == "__main__":
    with sync_playwright() as p, ExitStack() as stack:
        browser = p.chromium.launch(executable_path=shutil.which("chromium"))
        print(json.dumps(compare(browser, stack, list(map(Path, sys.argv[1:])))))
        browser.close()
