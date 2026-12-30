"""Compare first Saved panel opens on fresh documents with zero and twelve reports."""
import argparse
from contextlib import ExitStack
import hashlib
import json
import math
from pathlib import Path
import platform
import shutil
import statistics

from playwright.sync_api import expect, sync_playwright

from bench_saved_edits import IDS, KEY, VIEWPORT, serve


FIXTURES = {"empty": [], "twelve": IDS}

OPEN = r"""async ({ids, current, key, url, verifySync}) => {
    await document.fonts.ready;
    const get = id => document.getElementById(id);
    get(current).scrollIntoView({behavior:"instant"});
    const button = get("report-saved"), toggle = get("save-current");
    const panel = get("saved-panel"), list = get("saved-list");
    const state = el => JSON.parse(el.dataset.gpuiState);
    const pinned = ids.includes(current);
    if (!panel.hidden || list.children.length || !button.offsetHeight || state(button).expanded !== false)
        throw Error("Expected a closed Saved panel");
    function check() {
        if (location.href !== url || window.__gpuiDocs?.instance || !get("perf-panel-live").hidden ||
            panel.hidden || button.getAttribute("aria-expanded") !== "true" ||
            state(button).expanded !== true || state(button).disabled !== false ||
            toggle.disabled || state(toggle).disabled !== false ||
            toggle.getAttribute("aria-pressed") !== String(pinned) || state(toggle).pressed !== pinned ||
            toggle.lastElementChild.textContent !== get(current).textContent ||
            get("saved-count").textContent.trim() !== String(ids.length) ||
            JSON.stringify(JSON.parse(localStorage.getItem(key))) !== JSON.stringify(ids) ||
            list.children.length !== ids.length)
            throw Error("Saved panel, agent, storage or route mismatch");
        ids.forEach((id, index) => {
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
    if (verifySync) {
        button.click();
        check(); // Before MutationObserver delivery can repair stale metadata.
        return;
    }
    const start = performance.now();
    button.click();
    await Promise.resolve();
    void document.body.offsetHeight;
    const elapsed = performance.now() - start;
    check();
    if (!panel.offsetHeight || !toggle.offsetHeight) throw Error("Panel not visible");
    return elapsed;
}"""


def stats(samples):
    return dict(median_ms=round(statistics.median(samples), 6),
                p95_ms=sorted(samples)[math.ceil(.95 * len(samples)) - 1])


def measure(browser, sites, args, trial=OPEN):
    results, pages, errors = {}, {}, []
    with ExitStack() as stack:
        for name, site in sites.items():
            digest = hashlib.sha256((site / "performance/index.html").read_bytes()).hexdigest()
            finder = hashlib.sha256((site / "performance/finder.js").read_bytes()).hexdigest()
            css = hashlib.sha256((site / "performance/finder.css").read_bytes()).hexdigest()
            results[name] = dict(html_sha256=digest, finder_sha256=finder, css_sha256=css)
            url = stack.enter_context(serve(site))
            for fixture, ids in FIXTURES.items():
                results[name][fixture] = dict(samples_ms=[])
                page = browser.new_page(viewport=VIEWPORT, reduced_motion="reduce")
                stack.callback(page.close)
                page.on("pageerror", lambda error: errors.append(str(error)))
                page.on("requestfailed", lambda req: errors.append(req.url))
                page.on("request", lambda req: errors.append(req.url) if
                        "/performance/live.js" in req.url or "/wasm/" in req.url or ".wasm" in req.url else None)
                page.add_init_script(f"localStorage.setItem({json.dumps(KEY)}, JSON.stringify({json.dumps(ids)}))")
                pages[name, fixture] = page, url

        # Switch fixture order every two pairs so both arms lead in both positions.
        for i in range(-args.warmups - 1, args.samples):
            verify = i == -args.warmups - 1
            for fixture in reversed(FIXTURES) if (i // 2) % 2 else FIXTURES:
                for name in reversed(sites) if i % 2 else sites:
                    page, url = pages[name, fixture]
                    if verify:
                        page.goto(url)
                    else:
                        page.reload()
                    expect(page.locator("#report-saved")).to_be_visible()
                    expect(page.locator("#" + IDS[-1])).to_be_visible()
                    elapsed = page.evaluate(trial, dict(ids=FIXTURES[fixture], current=IDS[-1],
                                                       key=KEY, url=url, verifySync=verify))
                    if errors:
                        raise RuntimeError(errors)
                    if i >= 0:
                        results[name][fixture]["samples_ms"].append(round(elapsed, 6))
    for result in results.values():
        for fixture in FIXTURES:
            row = result[fixture]
            samples = row["samples_ms"]
            row.update(stats(samples), baseline_first=stats(samples[::2]), candidate_first=stats(samples[1::2]))
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", type=Path, required=True)
    parser.add_argument("--candidate", type=Path, default=Path(__file__).resolve().parents[1] / "_site")
    parser.add_argument("--warmups", type=int, default=4)
    parser.add_argument("--samples", type=int, default=30)
    args = parser.parse_args()
    if args.warmups < 0 or args.samples < 2:
        parser.error("Require nonnegative warmups and at least two samples for both orders")
    with sync_playwright() as pw:
        browser = pw.chromium.launch(headless=True, executable_path=shutil.which("chromium"))
        results = measure(browser, dict(baseline=args.baseline, candidate=args.candidate), args)
        print(json.dumps(dict(
            chromium=browser.version, platform=platform.platform(), viewport=VIEWPORT,
            ids=IDS, current=IDS[-1], warmups=args.warmups, samples=args.samples,
            order=("Paired by index, baseline first on even indices, candidate first on odd indices. "
                   "Empty fixture first on indices 0 and 1 of each four, twelve first on 2 and 3."),
            scope=("Headless Chromium, reduced motion. First synthetic Saved click in each fresh "
                   "document through a microtask checkpoint and forced layout, in ms. Nearest-rank p95. "
                   "Synchronous agent checks on separate untimed documents and settled checks after timing. "
                   "Excludes navigation, setup, paint, physical input and live benchmarks."),
            results=results), indent=2))
        browser.close()


if __name__ == "__main__":
    main()
