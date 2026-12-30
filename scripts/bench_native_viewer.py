"""Measure a Linux guide viewer cycle with an already decoded Button thumbnail.

Use a fresh Chromium context per saved theme with normal caching. The first
open is separate from repeated opens. Synthetic clicks and forced geometry
include neither physical input nor presentation. Close waits for the browser's
queued dialog event, so its elapsed time includes scheduling.
"""
import argparse
from contextlib import contextmanager
from functools import partial
import hashlib
from http.server import ThreadingHTTPServer
import json
import math
from pathlib import Path
import platform
import shutil
import statistics
import threading
from urllib.parse import urlsplit

from playwright.sync_api import sync_playwright

from bench_native_previews import Handler, VIEWPORT


TRIAL = """async (trigger, repeats) => {
    const source = document.querySelector('[data-native-id="button"] img');
    const cycle = async () => {
        const start = performance.now();
        trigger.click();
        const dialog = document.getElementById("native-viewer");
        const image = dialog.querySelector("img");
        image.getBoundingClientRect();
        const layout = performance.now();
        await image.decode();
        const decoded = performance.now();
        const rect = image.getBoundingClientRect();
        if (!dialog.matches(":modal") || rect.width !== 760 || rect.height !== 320 ||
            image.naturalWidth !== 760 || image.naturalHeight !== 320 ||
            dialog.dataset.nativeCurrent !== "button" ||
            dialog.dataset.gpuiTheme !== document.documentElement.dataset.theme ||
            image.currentSrc !== source.currentSrc || !dialog.contains(document.activeElement))
            throw Error("Viewer source, geometry or focus mismatch");
        const close = dialog.querySelector("[data-viewer-close]");
        const closed = new Promise(resolve => dialog.addEventListener("close", resolve, {once:true}));
        const closing = performance.now();
        close.click();
        const sync = performance.now();
        if (dialog.open) throw Error("Viewer stayed open");
        let timeout;
        await Promise.race([closed, new Promise((_, reject) => {
            timeout = setTimeout(() => reject(Error("Missing close event")), 5000);
        })]);
        clearTimeout(timeout);
        const end = performance.now();
        if (dialog.querySelector("img") || dialog.hasAttribute("data-native-current") ||
            dialog.hasAttribute("data-gpui-theme")) throw Error("Stale viewer state after close");
        if (document.activeElement !== trigger) throw Error("Lost viewer trigger focus");
        return [layout - start, decoded - start, sync - closing, end - closing].map(ms => +ms.toFixed(3));
    };
    const first = await cycle();
    const samples = [];
    for (let i = 0; i < repeats; i++) samples.push(await cycle());
    return [first, ...samples];
}"""


def run_trial(browser, origin, theme, pngs, script, options):
    with browser.new_context(viewport=VIEWPORT, reduced_motion="reduce",
                             service_workers="block") as context:
        page = context.new_page()
        page.add_init_script(f"localStorage.setItem('gk-docs-theme', '{theme}')")
        page.goto(origin + "/platforms/linux/")
        trigger = page.locator("button[data-native-zoom=button]")
        trigger.scroll_into_view_if_needed()
        trigger.focus()
        page.locator('[data-native-id="button"] img').evaluate(
            "async image => { await document.fonts.ready; await image.decode(); }")
        page.wait_for_load_state("networkidle")
        path = page.locator('[data-native-id="button"] img').evaluate("el => new URL(el.currentSrc).pathname")
        if path != "/platforms/previews/" + ("light/" if theme == "light" else "") + "button.png":
            raise ValueError(f"Unexpected preview {path}")
        if page.locator("html").get_attribute("data-theme") != theme:
            raise ValueError("Saved theme mismatch")
        start = len(pngs)
        rows = trigger.evaluate(script, options)
        # Navigation's networkidle may already be satisfied. Allow pending image
        # work to reach the local HTTP server outside the timed interval.
        page.evaluate("() => new Promise(done => requestAnimationFrame(() => requestAnimationFrame(done)))")
        if len(pngs) != start:
            raise ValueError(f"Unexpected PNG GETs during trial: {len(pngs) - start}")
        return rows


def measure(browser, origin, theme, repeats, pngs):
    rows = run_trial(browser, origin, theme, pngs, TRIAL, repeats)
    result = {"additional_png_gets": 0}
    for key, (first, *samples) in zip(
            ("open_layout_ms", "open_decode_ms", "close_sync_ms", "close_event_ms"), zip(*rows)):
        result[key] = dict(first=first, samples=samples, median=statistics.median(samples),
                           p95=sorted(samples)[math.ceil(.95 * repeats) - 1])
    return result


@contextmanager
def serve(site):
    pngs = []

    class CountImages(Handler):
        def do_GET(self):
            if urlsplit(self.path).path.endswith(".png"):
                pngs.append(1)
            super().do_GET()

    with ThreadingHTTPServer(("127.0.0.1", 0), partial(CountImages, directory=site)) as server:
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            origin = f"http://127.0.0.1:{server.server_port}"
            yield origin, pngs
        finally:
            server.shutdown()
            thread.join()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("site", type=Path)
    parser.add_argument("--repeats", type=int, default=40)
    args = parser.parse_args()
    if args.repeats < 1:
        parser.error("--repeats must be positive")
    root = args.site / "platforms"
    inputs = {name: hashlib.sha256((root / name).read_bytes()).hexdigest()
              for name in ("linux/index.html", "previews.js", "catalog.css")}
    with serve(args.site) as (origin, pngs), sync_playwright() as playwright:
        browser = playwright.chromium.launch(executable_path=shutil.which("chromium"))
        results = {theme: measure(browser, origin, theme, args.repeats, pngs)
                   for theme in ("light", "dark")}
        print(json.dumps(dict(chromium=browser.version, host=platform.platform(),
                              viewport=VIEWPORT, sha256=inputs, **results), separators=(",", ":")))
        browser.close()


if __name__ == "__main__":
    main()
