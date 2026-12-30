"""Measure alternating filter and clear events on the built UI Kit report picker."""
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


VIEWPORT = {"width": 1360, "height": 900}
WARMUPS, BATCHES, REPEATS = 4, 30, 10
QUERIES = {"rating": "rating", "empty": ""}

TRIAL = r"""async (input, {queries, warmups, batches, repeats, url}) => {
    await document.fonts.ready;
    const panel = document.getElementById("perf-panel-kit");
    const jump = input.closest(".report-jump");
    const list = jump.querySelector('[role="listbox"]');
    const headings = [...panel.querySelectorAll("h2[id]")];
    const cases = Object.entries(queries).map(([name, query]) => {
        const labels = headings.filter(h => (h.id + " " + h.textContent).toLowerCase().includes(query))
                               .map(h => [h.id, h.textContent.trim().replace(/\s+/g, " ")]);
        return {name, query, labels, samples:[]};
    });
    if (!cases[0].labels.length || cases[0].labels.length >= headings.length)
        throw Error("Expected a nonempty subset of UI Kit reports");
    function check(query, labels) {
        const visible = [...list.querySelectorAll('[role="option"]')].filter(el => el.offsetHeight);
        const active = document.getElementById(input.getAttribute("aria-activedescendant"));
        const state = JSON.parse(input.dataset.gpuiState);
        if (document.activeElement !== input || input.value !== query || !input.offsetHeight ||
            input.getAttribute("aria-expanded") !== "true" || state.expanded !== true || state.filled !== !!query || state.disabled !== false ||
            input.getAttribute("aria-controls") !== list.id || !list.offsetHeight ||
            !active || active !== visible[0] || active.getAttribute("aria-selected") !== "true")
            throw Error("Invalid focus, expansion or active option");
        const rect = active.getBoundingClientRect();
        if (!active.contains(document.elementFromPoint(rect.x + rect.width / 2, rect.y + rect.height / 2)))
            throw Error("Active option is obscured");
        if (visible.length !== labels.length || visible.some((el, i) =>
            el.textContent.trim() !== labels[i][1] || el.dataset.gpuiId !== "bench-option-" + labels[i][0] ||
            JSON.parse(el.dataset.gpuiState).selected !== (i === 0)))
            throw Error("Filtered report count or order differs from the UI Kit headings");
        if (location.href !== url || window.__gpuiDocs?.instance || !document.getElementById("perf-panel-live").hidden ||
            document.getElementById("perf-tab-kit").getAttribute("aria-selected") !== "true")
            throw Error("Unexpected navigation, tab change or live module");
    }
    async function edit(query) {
        input.value = query;
        const event = new Event("input", {bubbles:true});
        const start = performance.now();
        input.dispatchEvent(event);
        await Promise.resolve();
        void document.body.offsetHeight;
        return performance.now() - start;
    }

    // Open outside the timer so even the first filter starts with all options.
    await edit("");
    check("", cases[1].labels);
    for (let b = -warmups; b < batches; b++) {
        const elapsed = {rating:0, empty:0};
        for (let i = 0; i < repeats; i++) {
            for (const {name, query, labels} of cases) {
                elapsed[name] += await edit(query);
                check(query, labels);
            }
        }
        if (b >= 0)
            for (const row of cases) row.samples.push(elapsed[row.name] / repeats);
    }
    return Object.fromEntries(cases.map(({name, labels, samples}) =>
        [name, {count:labels.length, samples}]));
}"""


def summary(values):
    samples = [round(value, 6) for value in values]
    return dict(samples_ms_per_input=samples, median_ms=statistics.median(samples),
                p95_ms=sorted(samples)[math.ceil(.95 * len(samples)) - 1])


def measure(browser, url):
    errors = []
    page = browser.new_page(viewport=VIEWPORT, reduced_motion="reduce")
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.on("requestfailed", lambda req: errors.append(req.url))
    page.on("request", lambda req: errors.append(req.url) if
            "/performance/live.js" in req.url or "/wasm/" in req.url or ".wasm" in req.url else None)
    page.goto(url)
    field = page.locator('#perf-panel-kit .report-jump input[role="combobox"]')
    expect(field).to_be_visible()
    field.scroll_into_view_if_needed()
    field.focus()
    data = field.evaluate(TRIAL, dict(queries=QUERIES, warmups=WARMUPS, batches=BATCHES, repeats=REPEATS, url=url))
    expect(page).to_have_url(url)
    if errors:
        raise RuntimeError(errors)
    results = {name: dict(query=query, count=data[name]["count"], **summary(data[name]["samples"]))
               for name, query in QUERIES.items()}
    combined = summary((a+b)/2 for a, b in zip(data["rating"]["samples"], data["empty"]["samples"]))
    return dict(results=results, **combined)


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
            data = measure(browser, f"http://127.0.0.1:{server.server_port}/gpui-c/performance/#bench-kit")
            print(json.dumps(dict(
                chromium=browser.version, platform=platform.platform(), viewport=VIEWPORT,
                html_sha256=digest, warmups=WARMUPS, batches=BATCHES, repeats=REPEATS,
                scope=("Warm UI Kit report picker in headless Chromium with reduced motion. Each batch "
                       "alternates rating and empty input. Synthetic dispatch through a "
                       "microtask checkpoint and forced layout. Median and nearest-rank p95 of batch means "
                       "in ms per input, combined and per query. Excludes opening, value assignment, "
                       "verification, paint, keyboard latency, navigation and live benchmarks."),
                **data), indent=2))
            browser.close()
        finally:
            server.shutdown()


if __name__ == "__main__":
    main()
