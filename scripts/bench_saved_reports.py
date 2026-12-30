"""Time synthetic Saved panel open/close pairs on the built performance page."""
import argparse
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


KEY = "gpui-c.saved-reports.v1"
VIEWPORT = {"width": 1360, "height": 900}
WARMUPS, BATCHES, REPEATS = 4, 30, 10

BATCH = """async ({ids, key, repeats}) => {
    const button = document.getElementById("report-saved");
    const count = document.getElementById("saved-count");
    const panel = document.getElementById("saved-panel");
    const list = document.getElementById("saved-list");
    const url = location.href;
    function check(open, height) {
        const state = JSON.parse(button.dataset.gpuiState);
        if (panel.hidden === open || (height > 0) !== open ||
            button.getAttribute("aria-expanded") !== String(open) || state.expanded !== open ||
            state.disabled !== false || count.textContent.trim() !== String(ids.length) || location.href !== url)
            throw Error("Saved panel, agent or route state mismatch");
        if (open) {
            const links = [...list.querySelectorAll("a")];
            if (links.length !== ids.length || links.some((a, i) =>
                a.hash !== "#" + ids[i] || a.dataset.gpuiId !== "saved-link-" + ids[i] || !a.textContent.trim() ||
                a.dataset.gpuiAction !== "navigate" || JSON.parse(a.dataset.gpuiState).disabled !== false))
                throw Error("Unexpected saved links or action metadata");
        }
    }
    check(false, panel.offsetHeight);
    let elapsed = 0;
    for (let i = 0; i < repeats; ++i) {
        for (const open of [true, false]) {
            const start = performance.now();
            button.click();
            await Promise.resolve();
            void document.body.offsetHeight;
            const height = panel.offsetHeight;
            elapsed += performance.now() - start;
            check(open, height);
        }
    }
    if (window.__gpuiDocs?.instance || !document.getElementById("perf-panel-live").hidden ||
        document.getElementById("perf-tab-desktop").getAttribute("aria-selected") !== "true")
        throw Error("Unexpected live mount or tab change");
    if (JSON.stringify(JSON.parse(localStorage.getItem(key))) !== JSON.stringify(ids))
        throw Error("Saved IDs changed");
    return elapsed / repeats;
}"""


def measure(browser, url):
    errors, pages, results = [], {}, {}
    ids = []
    for name in ("empty", "twelve"):
        # Separate contexts keep the two fixtures' localStorage independent.
        page = pages[name] = browser.new_page(viewport=VIEWPORT, reduced_motion="reduce")
        page.on("pageerror", lambda error: errors.append(str(error)))
        page.on("requestfailed", lambda req: errors.append(req.url))
        page.on("request", lambda req: errors.append(req.url) if
                "/performance/live.js" in req.url or "/wasm/" in req.url or ".wasm" in req.url else None)
        page.add_init_script(f"localStorage.setItem({json.dumps(KEY)}, JSON.stringify({json.dumps(ids)}))")
        page.goto(url)
        expect(page.locator("#report-saved")).to_be_visible()
        page.evaluate("document.fonts.ready")
        results[name] = dict(count=len(ids), ids=ids, samples_ms_per_pair=[])
        if name == "empty":
            ids = page.locator(".perf-panel h2[id]").evaluate_all("els => els.slice(0, 12).map(el => el.id)")
            if len(set(ids)) != 12 or not all(ids):
                raise RuntimeError("Expected twelve distinct report IDs")

    for batch in range(-WARMUPS, BATCHES):
        for name in reversed(pages) if batch % 2 else pages:
            row = results[name]
            elapsed = pages[name].evaluate(BATCH, dict(ids=row["ids"], key=KEY, repeats=REPEATS))
            if errors:
                raise RuntimeError(errors)
            if batch >= 0:
                row["samples_ms_per_pair"].append(round(elapsed, 6))
    for row in results.values():
        samples = sorted(row["samples_ms_per_pair"])
        row["median_ms"] = statistics.median(samples)
        row["p95_ms"] = samples[math.ceil(.95 * len(samples)) - 1]
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--site-dir", type=Path, default=Path(__file__).resolve().parents[1] / "_site")
    site = parser.parse_args().site_dir.resolve()
    digest = hashlib.sha256((site / "performance/index.html").read_bytes()).hexdigest()

    class Handler(make_handler(str(site), "/gpui-c/")):
        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            browser = pw.chromium.launch(headless=True, executable_path=shutil.which("chromium"))
            results = measure(browser, f"http://127.0.0.1:{server.server_port}/gpui-c/performance/")
            print(json.dumps(dict(
                chromium=browser.version, platform=platform.platform(), viewport=VIEWPORT,
                html_sha256=digest, warmups=WARMUPS, batches=BATCHES, repeats=REPEATS,
                order="Alternating empty then twelve, twelve then empty. Samples paired by index.",
                scope=("Headless Chromium, reduced motion, two warmed pages. Each sample is mean ms per "
                       "synthetic open plus close, including a microtask checkpoint and forced layout after "
                       "each click. Median and nearest-rank p95 over batch means. Excludes setup, checks, "
                       "paint, physical input, navigation and live benchmarks."),
                results=results), indent=2))
            browser.close()
        finally:
            server.shutdown()


if __name__ == "__main__":
    main()
