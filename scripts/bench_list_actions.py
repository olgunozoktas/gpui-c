"""Benchmark the generated virtual-list preview. Run after building _site."""
import json
import math
import shutil
import threading
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from statistics import median

from playwright.sync_api import sync_playwright


SITE = Path(__file__).resolve().parents[1] / "_site"
ROWS = [250000, 123, 765432, 0, 900001, 10000, 524288, 1,
        999980, 43731, 700003, 24, 888888, 432101, 501, 999999]
PAIRS = 8
VIEWPORT = {"width": 1360, "height": 900}


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


WORKLOAD = """({rows, pairs, simd}) => {
    const {runtime, instance: api} = window.__gpuiDocs;
    const {hasSimd128, wasmFile, manifest} = runtime.meta;
    const id = "11001";
    if (hasSimd128 !== simd) throw Error("Unexpected WASM variant: " + wasmFile);
    if (!api.inspect(id) || typeof api.scrollToRow !== "function")
        throw Error("Rebuild _site with virtual-list actions enabled");
    const canvas = document.querySelector("#gpui-demo-canvas");
    const methods = ["scrollToRow", "setPropF32"];
    const timings = {scrollToRow: [], setPropF32: []};
    const expected = [];
    // Every block ends at the same bottom-clamped offset. A warm-up pair
    // exercises both call paths before collecting samples.
    for (let pair = -1; pair < pairs; pair++) {
        for (const method of pair % 2 ? [...methods].reverse() : methods) {
            const samples = [];
            for (const [i, row] of rows.entries()) {
                const start = performance.now();
                const accepted = method === "scrollToRow"
                    ? api.scrollToRow(id, row)
                    : api.setPropF32(14, row * 24);
                const rc = api.stepNow(performance.now());
                const elapsed = performance.now() - start;
                if (accepted === false || rc < 0 || !(rc & 1))
                    throw Error(method + " failed to render row " + row + ", rc=" + rc);
                const {state} = api.inspect(id);
                const {firstRow, endRow} = state;
                const scroll = api.getProp("scroll");
                const mirror = document.querySelector('[data-gpui-mirror][data-gpui-id="11001"]');
                if (state.rowCount !== 1000000 || state.rowHeight !== 24 ||
                    state.offset !== Math.min(row * 24, state.maxOffset) ||
                    scroll !== Math.fround(state.offset) ||
                    !Number.isInteger(firstRow) || !Number.isInteger(endRow) ||
                    firstRow < 0 || firstRow > row || row >= endRow || endRow > 1000000 ||
                    !Number.isFinite(scroll) || scroll < 0 || scroll > row * 24 ||
                    (scroll !== row * 24 && endRow !== 1000000) ||
                    mirror?.dataset.gpuiState !== JSON.stringify(state))
                    throw Error(method + " invalid visible state: " + JSON.stringify({row, state, scroll}));
                const visible = {row, firstRow, endRow, scroll, offset: state.offset};
                if (!expected[i]) expected.push(visible);
                if (JSON.stringify(visible) !== JSON.stringify(expected[i]))
                    throw Error("Inconsistent jump: " + JSON.stringify([expected[i], visible]));
                samples.push(elapsed);
            }
            if (pair >= 0) timings[method].push(samples);
        }
    }
    return {
        wasmFile, sha256: manifest.files[wasmFile].sha256,
        version: document.querySelector(".brand-ver").textContent,
        canvas: [canvas.width, canvas.height], visible: expected, timings
    };
}"""


def summarize(blocks):
    values = sorted(value for block in blocks for value in block)
    return {
        "median_ms": median(values),
        "p95_ms": values[math.ceil(.95 * len(values)) - 1],
        "p99_ms": values[math.ceil(.99 * len(values)) - 1],
        "block_medians_ms": [median(block) for block in blocks],
        "raw_ms": blocks,
    }


def measure(browser, url, variant):
    page = browser.new_page(viewport=VIEWPORT, reduced_motion="reduce")
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    try:
        page.goto(url + ("?variant=scalar" if variant == "scalar" else "?variant=auto"))
        page.wait_for_function("() => window.__gpuiDocs?.instance?.describe()?.id === 'virtual-list'")
        result = page.evaluate(WORKLOAD, {"rows": ROWS, "pairs": PAIRS, "simd": variant == "simd128"})
        if errors:
            raise RuntimeError(errors)
        result["methods"] = {key: summarize(blocks) for key, blocks in result.pop("timings").items()}
        return result
    finally:
        page.close()


def main():
    handler = partial(Handler, directory=str(SITE))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{server.server_port}/components/virtual-list/"
        try:
            browser = p.chromium.launch(executable_path=shutil.which("chromium"))
            report = {
                "chromium": browser.version,
                "viewport": VIEWPORT,
                "rows": 1000000, "row_height_px": 24, "list_id": "11001",
                "zero_based_jumps": ROWS, "warmup_pairs": 1, "measured_pairs": PAIRS,
                "methodology": (
                    "Alternate API order per pair, starting with scrollToRow. Each block follows "
                    "zero_based_jumps. performance.now measures the public call through stepNow, "
                    "including synchronous canvas and DOM updates. Excludes inspection, Playwright "
                    "transport and waiting for browser presentation. Median and nearest-rank p95 "
                    "and p99 pool individual jumps per API and variant."
                ),
                "variants": {v: measure(browser, url, v) for v in ("scalar", "simd128")},
            }
            browser.close()
        finally:
            server.shutdown()
    print(json.dumps(report, indent=2, allow_nan=False))


if __name__ == "__main__":
    main()
