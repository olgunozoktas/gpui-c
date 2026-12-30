"""Compare closed mobile drawer handling in two generated GPUI-C sites."""
import argparse
from contextlib import ExitStack, contextmanager
import hashlib
from http.server import ThreadingHTTPServer
import json
import math
from pathlib import Path
import platform
import shutil
import statistics
import threading

from playwright.sync_api import expect, sync_playwright
from serve_static import make_handler


VIEWPORT = {"width": 390, "height": 790}
WARMUPS, BATCHES, CLICKS = 5, 80, 100

SETUP = """async count => {
  await document.fonts.ready;
  const menu = document.querySelector("#menu");
  const main = document.querySelector("main");
  const sidebar = document.querySelector("#sidebar");
  const url = location.href;
  const observer = new MutationObserver(() => {});
  observer.observe(menu, {attributes:true, childList:true, characterData:true, subtree:true});
  function checkClosed() {
    if (location.href !== url || !main.isConnected || !menu.isConnected ||
        menu.getAttribute("aria-expanded") !== "false" || sidebar.classList.contains("expanded") ||
        JSON.parse(menu.dataset.gpuiState).expanded !== false)
      throw Error("Expected a closed drawer on the original page");
  }
  window.outside = () => main.dispatchEvent(new MouseEvent("click", {bubbles:true, cancelable:true}));
  window.batch = () => {
    checkClosed();
    observer.takeRecords();
    const start = performance.now();
    for (let i=0; i<count; i++) window.outside();
    const elapsed = performance.now() - start;
    const mutations = observer.takeRecords().length;
    checkClosed();
    return {ms:+(elapsed/count).toFixed(7), mutations};
  };
}"""


def check_menu(page, updated):
    menu = page.locator("#menu")
    sidebar = page.locator("#sidebar")
    expect(menu).to_be_visible()
    expect(sidebar).to_be_hidden()
    menu.click()
    expect(menu).to_have_attribute("aria-expanded", "true")
    expect(sidebar.locator('a[aria-current="page"]') if updated else sidebar.locator("a").first).to_be_focused()
    page.wait_for_function("JSON.parse(document.querySelector('#menu').dataset.gpuiState).expanded === true")
    page.keyboard.press("Escape")
    expect(menu).to_have_attribute("aria-expanded", "false")
    expect(sidebar).to_be_hidden()
    page.wait_for_function("JSON.parse(document.querySelector('#menu').dataset.gpuiState).expanded === false")


@contextmanager
def site(browser, root, updated):
    class Handler(make_handler(str(root.resolve()), "/gpui-c/")):
        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        page = browser.new_page(viewport=VIEWPORT)
        errors = []
        page.on("pageerror", lambda error: errors.append(str(error)))
        try:
            page.goto(f"http://127.0.0.1:{server.server_port}/gpui-c/ui/account.html")
            page.evaluate(SETUP, CLICKS)
            check_menu(page, updated)
            yield page
            check_menu(page, updated)
            if errors:
                raise RuntimeError(errors)
        finally:
            page.close()
            server.shutdown()


def compare(browser, builds):
    results = {}
    with ExitStack() as stack:
        pages = {}
        for version, root in builds.items():
            hashes = {name: hashlib.sha256((root / "ui" / name).read_bytes()).hexdigest()
                      for name in ("SHA256SUMS", "account.html", "account.js", "docs.js", "docs.css", "theme.js")}
            results[version] = dict(sha256=hashes, docs_js_bytes=(root / "ui/docs.js").stat().st_size,
                                    samples_ms_per_click=[], mutations_per_batch=[])
            pages[version] = stack.enter_context(site(browser, root, version == "after"))
        for i in range(-WARMUPS, BATCHES):
            for version in reversed(pages) if i % 2 else pages:
                sample = pages[version].evaluate("() => window.batch()")
                if i >= 0:
                    results[version]["samples_ms_per_click"].append(sample["ms"])
                    results[version]["mutations_per_batch"].append(sample["mutations"])
    for row in results.values():
        total = row["mutations_total"] = sum(row["mutations_per_batch"])
        row["mutations_per_click"] = total / (BATCHES * CLICKS)
        samples = sorted(row["samples_ms_per_click"])
        row["summary_ms_per_click"] = dict(median=statistics.median(samples),
                                           p95=samples[math.ceil(0.95 * len(samples)) - 1])
    return results


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    builds = vars(parser.parse_args())
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        results = compare(browser, builds)
        print(json.dumps({
            "platform": platform.platform(), "chromium": browser.version, "viewport": VIEWPORT,
            "route": "/gpui-c/ui/account.html", "warmups": WARMUPS, "batches": BATCHES,
            "clicks_per_batch": CLICKS,
            "scope": "Headless Chromium. Alternate build order per paired batch. Closed drawer, "
                     "synthetic bubbling click creation and dispatch on main with MutationObserver "
                     "active. Count synchronous #menu subtree mutation records including same-value "
                     "writes. Exclude record collection, deferred observers, checks, layout and paint. "
                     "Median and nearest-rank p95 of batch means. Verify menu opening, expected link "
                     "focus, Escape dismissal and metadata before and after measurement.",
            "results": results,
        }, separators=(",", ":")))
        browser.close()
