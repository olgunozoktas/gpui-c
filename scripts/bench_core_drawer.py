"""Compare mobile sidebar target geometry on two built Android guide pages."""
import argparse
import hashlib
from http.server import ThreadingHTTPServer
import json
from pathlib import Path
from itertools import product
import platform
import shutil
import threading

from playwright.sync_api import expect, sync_playwright
from serve_static import make_handler


ROUTE = "/gpui-c/platforms/android/"
VIEWPORTS = ((320, 790), (390, 790), (568, 320))

MEASURE = """async () => {
  const sidebar = document.querySelector("#sidebar");
  const menu = document.querySelector("#menu-toggle");
  const current = sidebar.querySelector('a[aria-current="page"]');
  const state = el => JSON.parse(el.dataset.gpuiState || "null");
  const frame = () => new Promise(resolve => requestAnimationFrame(resolve));
  function targets() {
    const links = {}, summaries = {};
    const ids = new Set();
    let at_least_44 = 0;
    for (const el of sidebar.querySelectorAll("a[href], summary")) {
      const rect = el.getBoundingClientRect();
      if (!rect.width || !rect.height || getComputedStyle(el).visibility !== "visible") continue;
      const id = el.dataset.gpuiId;
      if (!id || ids.has(id)) throw Error("Missing or duplicate sidebar control ID");
      ids.add(id);
      const group = el.matches("summary") ? summaries : links;
      group[id] = rect.height;
      if (rect.height >= 44) at_least_44++;
    }
    if (!Object.keys(links).length || !Object.keys(summaries).length)
      throw Error("Missing sidebar links or summaries");
    return {total:ids.size, at_least_44, links, summaries};
  }
  await document.fonts.ready;
  await frame();
  await frame();
  const header = document.querySelector(".topbar").getBoundingClientRect();
  const drawer = sidebar.getBoundingClientRect();
  const rect = current.getBoundingClientRect();
  const hit = document.elementFromPoint(rect.x + rect.width/2, rect.y + rect.height/2);
  const visible = rect.width > 0 && rect.height > 0 && current.contains(hit) &&
    rect.left >= Math.max(0,drawer.left) && rect.right <= Math.min(innerWidth,drawer.right) &&
    rect.top >= Math.max(0,drawer.top,header.bottom) && rect.bottom <= Math.min(innerHeight,drawer.bottom);
  const result = {
    width:innerWidth, height:innerHeight, header_bottom:header.bottom,
    sidebar_top:drawer.top, offset:drawer.top-header.bottom,
    current:{id:current.dataset.gpuiId, state:state(current), visible,
      active:current.classList.contains("active") && current.href === location.href &&
        sidebar.querySelectorAll('a[aria-current="page"]').length === 1,
      focused:document.activeElement === current},
    menu:{id:menu.dataset.gpuiId ?? null, expanded:menu.ariaExpanded, state:state(menu)},
    header_heights:Object.fromEntries(["menu-toggle","site-search","theme-toggle"].map(id =>
      [id,document.getElementById(id).getBoundingClientRect().height])),
    initial:targets()
  };
  for (const group of sidebar.querySelectorAll("details")) group.open = true;
  await frame();
  result.expanded = targets();
  return result;
}"""


def measure(browser, root):
    class Handler(make_handler(str(root.resolve()), "/gpui-c/")):
        def log_message(self, *_):
            pass

    hashes = {name: hashlib.sha256((root / name).read_bytes()).hexdigest()
              for name in ("platforms/android/index.html", "assets/styles.css", "assets/docs-app.js")}
    rows = []
    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            for (width, height), zoom, theme in product(VIEWPORTS, (100, 200), ("dark", "light")):
                page = browser.new_page(viewport={"width": width, "height": height}, reduced_motion="reduce")
                errors = []
                page.on("pageerror", lambda error: errors.append(str(error)))
                try:
                    page.goto(f"http://127.0.0.1:{server.server_port}{ROUTE}")
                    if theme == "light":
                        page.locator("#theme-toggle").click()
                    expect(page.locator("html")).to_have_attribute("data-theme", theme)
                    page.evaluate("z => document.documentElement.style.fontSize = z + '%'", zoom)
                    menu = page.locator("#menu-toggle")
                    menu.click()
                    expect(menu).to_have_attribute("aria-expanded", "true")
                    expect(page.locator("#sidebar")).to_be_visible()
                    rows.append(dict(page.evaluate(MEASURE), zoom=zoom, theme=theme))
                    if errors:
                        raise RuntimeError(errors)
                finally:
                    page.close()
        finally:
            server.shutdown()
    return dict(sha256=hashes, viewports=rows)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    builds = vars(parser.parse_args())
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        results = {name: measure(browser, root) for name, root in builds.items()}
        print(json.dumps({
            "platform": platform.platform(), "chromium": browser.version, "route": ROUTE,
            "scope": "Headless Chromium, reduced motion. Root font size in percent. CSS pixel bounding heights by control ID, "
                     "including offscroll rendered links and summaries on menu open and after opening "
                     "all details. Offset is sidebar top minus header bottom. Current link visibility "
                     "requires full bounds below header inside viewport and sidebar, plus center hit.",
            "results": results,
        }, separators=(",", ":")))
        browser.close()
    if not all(all(row["current"][key] for key in ("visible", "active", "focused"))
               for row in results["after"]["viewports"]):
        raise SystemExit("Current Android link visibility, active state or focus failed")
