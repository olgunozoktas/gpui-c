"""Check real paired dashboard runs and their downloads in Chromium."""
import argparse
import hashlib
from http.server import ThreadingHTTPServer
import json
import math
from pathlib import Path
import re
import shutil
import statistics
import threading

from playwright.sync_api import expect, sync_playwright
from serve_static import make_handler


def verify(data, site):
    assert data["schema"] == 1
    assert re.fullmatch(r"[0-9a-fA-F]{8}", data["hash"])
    assert data["warmupPairs"] == 1 and data["frames"] == 40
    assert len(data["trace"]) == 120 and all(map(math.isfinite, data["trace"]))
    rows = data["samples"]
    assert [row["first"] for row in rows] == ["scalar", "simd128"] * 2
    for variant in ("scalar", "simd128"):
        module = site / "wasm" / f"gpui-c-{variant}.wasm"
        assert data["sha256"][variant] == hashlib.sha256(module.read_bytes()).hexdigest()
        key = variant + "_ms"
        values = [row[key] for row in rows]
        assert all(type(v) in (float, int) and math.isfinite(v) and v > 0 for v in values)
        assert data["summary"][key] == dict(min=min(values), median=statistics.median(values),
                                             max=max(values))


def check(browser, base, site, width, mode, output):
    page = browser.new_page(viewport={"width": width, "height": 900})
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.goto(base + ("?variant=scalar" if mode == "scalar" else "") + "#bench-live")
    run = page.locator("#pair-run")
    save = page.locator("#pair-save")
    result = page.locator("#pair-result")
    status = page.locator("#pair-output")
    expect(run).to_be_enabled(timeout=15000)
    expect(save).to_be_disabled()
    expect(result).to_be_hidden()

    # Cancel before the browser can complete even a very fast run.
    run.evaluate("button => { button.click(); button.click(); }")
    expect(status).to_contain_text(re.compile("cancel", re.I))
    expect(save).to_be_disabled()
    expect(result).to_be_hidden()

    run.press("Enter")
    expect(save).to_be_enabled(timeout=60000)
    expect(result).to_be_visible()
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    with page.expect_download() as pending:
        save.click()
    download = pending.value
    data = json.loads(download.path().read_text())
    verify(data, site)
    medians = [data["summary"][key]["median"] for key in ("scalar_ms", "simd128_ms")]
    widths = result.locator("rect").evaluate_all("els => els.map(el => parseFloat(el.getAttribute('width')))")
    assert len(widths) == 2
    for width_pct, median in zip(widths, medians):
        assert math.isclose(width_pct, 100 * median / max(medians))
    assert save.evaluate("el => JSON.parse(el.dataset.gpuiState).disabled === false")
    if output:
        output.mkdir(parents=True, exist_ok=True)
        tag = f"pairs-{mode}-{width}"
        download.save_as(output / f"{tag}.json")
        result.screenshot(path=output / f"{tag}.png")

    page.locator("#pair-clear").press("Enter")
    expect(save).to_be_disabled()
    expect(result).to_be_hidden()
    expect(run).to_be_enabled()
    assert not errors, errors
    print(mode, width, data["hash"], data["summary"], flush=True)
    page.close()
    return data["hash"]


def failures(browser, base, site):
    # Exercise failed loads and mismatches without modifying the production site.
    page = browser.new_page()
    page.goto(base + "#bench-live")
    run = page.locator("#pair-run")
    expect(run).to_be_enabled(timeout=15000)
    source = (site / "performance/pairs.js").read_text()
    for match, replacement, expected in [
        ("if (!detectWasmSimd128())", "if (true)", "does not support SIMD128"),
        ("reference ??= result;", "if (reference) result.values[119]++; reference ??= result;", "outputs differ"),
        ("reference ??= result;", "if (reference) result.hash = 'other'; reference ??= result;", "outputs differ"),
        ("const ms = performance.now() - start;", "const ms = 0;", "Invalid timer"),
    ]:
        assert source.count(match) == 1
        url = "**/performance/pairs.js*"
        body = source.replace(match, replacement)
        page.context.route(url, lambda r: r.fulfill(content_type="text/javascript", body=body))
        run.click()
        expect(page.locator("#pair-output")).to_contain_text(expected, timeout=15000)
        expect(page.locator("#pair-save")).to_be_disabled()
        expect(page.locator("#pair-result")).to_be_hidden()
        expect(page.locator("#btn-run-benchmarks")).to_be_enabled()
        page.context.unroute(url)
    page.context.route("**/wasm/gpui-c-scalar.wasm*", lambda r: r.fulfill(status=503))
    run.click()
    expect(page.locator("#pair-output")).to_contain_text("503", timeout=15000)
    expect(page.locator("#pair-save")).to_be_disabled()
    page.close()
    print("Unsupported SIMD, output drift, clock and module failures excluded")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--site", type=Path, default=Path(__file__).resolve().parents[1] / "_site")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()

    class Handler(make_handler(str(args.site), "/gpui-c/")):
        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = p.chromium.launch(executable_path=shutil.which("chromium"))
        base = f"http://127.0.0.1:{server.server_port}/gpui-c/performance/"
        hashes = {check(browser, base, args.site, width, mode, args.output)
                  for width in (320, 1360) for mode in ("auto", "scalar")}
        assert len(hashes) == 1, hashes
        failures(browser, base, args.site)
        browser.close()
        server.shutdown()
