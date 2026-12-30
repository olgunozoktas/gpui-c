"""Compare first opening Saved and editing a full list on two built sites."""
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


KEY = "gpui-c.saved-reports.v1"
VIEWPORT = {"width": 1360, "height": 900}
# Keep the current report last so every cycle restores exactly the same order.
IDS = ["worker-pairs", "seek-clock", "inventory-profile", "table-scroll",
       "table-jumps", "table-cells", "table-seek", "showcase-work",
       "docs-scripts", "report-updates", "docs-search", "components"]

TRIAL = r"""async ({ids, key, cycles, countNodes, url}) => {
    await document.fonts.ready;
    const current = ids.at(-1);
    document.getElementById(current).scrollIntoView({behavior:"instant"});
    const get = id => document.getElementById(id);
    const button = get("report-saved"), toggle = get("save-current");
    const panel = get("saved-panel"), list = get("saved-list");
    const state = el => JSON.parse(el.dataset.gpuiState);
    if (!panel.hidden || list.children.length || !button.offsetHeight)
        throw Error("Expected an unopened Saved panel");
    function check(pinned) {
        const expected = pinned ? ids : ids.slice(0, -1);
        if (location.href !== url || window.__gpuiDocs?.instance || !get("perf-panel-live").hidden ||
            panel.hidden || !panel.offsetHeight || button.getAttribute("aria-expanded") !== "true" ||
            state(button).expanded !== true || toggle.disabled || state(toggle).disabled !== false ||
            toggle.getAttribute("aria-pressed") !== String(pinned) || state(toggle).pressed !== pinned ||
            get("saved-count").textContent.trim() !== String(expected.length) ||
            JSON.stringify(JSON.parse(localStorage.getItem(key))) !== JSON.stringify(expected) ||
            list.children.length !== expected.length)
            throw Error("Saved panel, agent, storage or route mismatch");
        expected.forEach((id, index) => {
            const row = list.children[index];
            const link = row.querySelector("a"), remove = row.querySelector("button");
            if (link.hash !== "#" + id || link.dataset.gpuiId !== "saved-link-" + id ||
                link.dataset.gpuiAction !== "navigate" || state(link).disabled !== false ||
                link.getAttribute("aria-current") !== (id === current ? "location" : null) ||
                state(link).current !== (id === current ? "location" : undefined) ||
                remove.dataset.gpuiId !== "saved-remove-" + id ||
                remove.dataset.gpuiAction !== "activate" || state(remove).disabled !== false)
                throw Error("Unexpected link, current report or remove metadata for " + id);
        });
    }
    let added = 0, removed = 0;
    const observer = countNodes && new MutationObserver(records => {
        for (const record of records) {
            added += record.addedNodes.length;
            removed += record.removedNodes.length;
        }
    });
    if (observer) observer.observe(list, {childList:true});
    async function click(el) {
        const start = performance.now();
        el.click();
        await Promise.resolve();
        void document.body.offsetHeight;
        return performance.now() - start;
    }
    const first = await click(button);
    check(true);
    const first_open = {ms:first, added, removed};
    added = removed = 0;
    let elapsed = 0;
    for (let i = 0; i < cycles; i++) {
        elapsed += await click(toggle);
        check(false);
        elapsed += await click(toggle);
        check(true);
    }
    if (observer) observer.disconnect();
    return {first_open, edit_cycle:{ms:elapsed / cycles, added, removed}};
}"""


@contextmanager
def serve(site):
    class Handler(make_handler(str(site.resolve()), "/gpui-c/")):
        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            yield f"http://127.0.0.1:{server.server_port}/gpui-c/performance/#{IDS[-1]}"
        finally:
            server.shutdown()


def measure(browser, sites, args):
    results, pages, errors = {}, {}, []
    with ExitStack() as stack:
        for name, site in sites.items():
            digest = hashlib.sha256((site / "performance/index.html").read_bytes()).hexdigest()
            results[name] = dict(html_sha256=digest)
            page = browser.new_page(viewport=VIEWPORT, reduced_motion="reduce")
            stack.callback(page.close)
            page.on("pageerror", lambda error: errors.append(str(error)))
            page.on("requestfailed", lambda req: errors.append(req.url))
            page.on("request", lambda req: errors.append(req.url) if
                    "/performance/live.js" in req.url or "/wasm/" in req.url or ".wasm" in req.url else None)
            page.add_init_script(f"localStorage.setItem({json.dumps(KEY)}, JSON.stringify({json.dumps(IDS)}))")
            pages[name] = page, stack.enter_context(serve(site))

        # One untimed pass per arm instruments the list without affecting the timing samples.
        for i in range(-args.warmups - 1, args.samples):
            count = i == -args.warmups - 1
            for name in reversed(pages) if i % 2 else pages:
                page, url = pages[name]
                if count:
                    page.goto(url)
                else:
                    page.reload()
                expect(page.locator("#report-saved")).to_be_visible()
                expect(page.locator("#" + IDS[-1])).to_be_visible()
                trial = page.evaluate(TRIAL, dict(ids=IDS, key=KEY, url=url, countNodes=count,
                                                  cycles=1 if count else args.cycles))
                if errors:
                    raise RuntimeError(errors)
                for metric, data in trial.items():
                    if count:
                        results[name][metric] = dict(added=data["added"], removed=data["removed"], samples_ms=[])
                    elif i >= 0:
                        results[name][metric]["samples_ms"].append(round(data["ms"], 6))
    for result in results.values():
        for metric in ("first_open", "edit_cycle"):
            row = result[metric]
            values = sorted(row["samples_ms"])
            row["median_ms"] = statistics.median(values)
            row["p95_ms"] = values[math.ceil(.95 * len(values)) - 1]
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", type=Path, required=True)
    parser.add_argument("--candidate", type=Path, default=Path(__file__).resolve().parents[1] / "_site")
    parser.add_argument("--warmups", type=int, default=4)
    parser.add_argument("--samples", type=int, default=30)
    parser.add_argument("--cycles", type=int, default=10)
    args = parser.parse_args()
    if args.warmups < 0 or min(args.samples, args.cycles) < 1:
        parser.error("Require nonnegative warmups and positive sample and cycle counts")
    with sync_playwright() as pw:
        browser = pw.chromium.launch(headless=True, executable_path=shutil.which("chromium"))
        results = measure(browser, dict(baseline=args.baseline, candidate=args.candidate), args)
        print(json.dumps(dict(
            chromium=browser.version, platform=platform.platform(), viewport=VIEWPORT,
            ids=IDS, current=IDS[-1], warmups=args.warmups, samples=args.samples, cycles=args.cycles,
            order="Paired by index, baseline first on even indices, candidate first on odd indices.",
            scope=("Headless Chromium with reduced motion. Fresh document per sample. First open in ms "
                   "and mean ms per remove + save cycle via the current selection toggle. Each synthetic "
                   "click includes a microtask checkpoint and forced layout. Excludes navigation, setup, "
                   "verification, paint, physical input and live benchmarks. Nearest-rank p95. Direct list "
                   "nodes added and removed in one separate untimed first open and one cycle."),
            results=results), indent=2))
        browser.close()


if __name__ == "__main__":
    main()
