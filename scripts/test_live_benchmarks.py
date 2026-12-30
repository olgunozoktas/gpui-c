"""Compare real browser exports and deterministic edge cases with a Python oracle."""
import argparse
import hashlib
from http.server import ThreadingHTTPServer
import json
from pathlib import Path
import shutil
import statistics
import threading

from playwright.sync_api import expect, sync_playwright
from serve_static import make_handler


def report(page):
    with page.expect_download() as pending:
        page.locator("#bench-download").click()
    data = json.loads(pending.value.path().read_text())
    assert pending.value.suggested_filename == "gpui-c-" + data["variant"] + ".json"
    rows = data["samples"]
    assert len(rows) == min(12, data["accepted"])
    assert len({r["hash"] for r in rows}) == 1
    for i, row in enumerate(rows, start=data["accepted"] - len(rows)):
        assert row["activeFirst"] == bool(i % 2)
    for key in ("scalar_us", "active_us", "layout_us", "seek_us", "dashboard_ms"):
        values = [row[key] for row in rows]
        assert data["summary"][key] == dict(min=min(values), max=max(values), median=statistics.median(values))
    return data


def real(browser, base, site, scalar, output):
    width = 320 if scalar else 1360
    page = browser.new_page(viewport={"width": width, "height": 900})
    page.goto(base + ("?variant=scalar" if scalar else "") + "#bench-live")
    run = page.locator("#btn-run-benchmarks")
    expect(run).to_be_enabled(timeout=15000)
    expect(page.locator("#bench-download")).to_be_disabled()
    requests = []
    page.on("request", lambda req: requests.append(req.url))
    for _ in range(6):
        run.press("Enter")
    expect(run).to_be_focused()
    data = report(page)
    assert not requests, requests
    variant = data["variant"]
    assert variant in ("scalar", "simd128") and (not scalar or variant == "scalar")
    assert data["accepted"] == 6 and data["rejected"] == 0
    assert data["workload"]["seekPasses"] * data["workload"]["seeksPerPass"] == 256000
    assert data["wasmSha256"] == hashlib.sha256((site / "wasm" / f"gpui-c-{variant}.wasm").read_bytes()).hexdigest()
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    assert page.locator("#bench-download").evaluate("e => JSON.parse(e.dataset.gpuiState).disabled === false")
    if output:
        output.mkdir(parents=True, exist_ok=True)
        tag = "scalar" if scalar else "auto"
        (output / (tag + ".json")).write_text(json.dumps(data, indent=2))
        page.locator("#bench-series").screenshot(path=output / (tag + ".png"))
    print(variant, data["accepted"], data["rejected"], data["summary"]["dashboard_ms"], flush=True)
    page.close()


def controlled(browser, base):
    page = browser.new_page()
    # Replace only this fixture's measurements, never the published report.
    page.add_init_script("""document.addEventListener("gpui-benchmark-ready", event => {
      const state = window.fixture = {n:0, hash:12, value:1, destroyed:0, order:[]};
      event.detail.exports = {
        gpui_wasm_bench_blend_us(p, flag) { state.order.push(flag); return state.blends?.[flag] ?? (state.n + 1 + flag); },
        gpui_wasm_bench_layout_us() { return ++state.n; },
        gpui_wasm_bench_vlist_us() { return state.value; },
        gpui_web_create() { return 1; },
        gpui_web_destroy() { state.destroyed++; },
        gpui_web_run_parity_trace() {
          const start = performance.now();
          while (performance.now() === start) {}
          return 0;
        },
        gpui_web_parity_trace_len() { return 40; },
        gpui_web_parity_fb_hash_lo() { return state.hash; }
      };
    }, {once:true});""")
    page.goto(base + "#bench-live")
    run = page.locator("#btn-run-benchmarks")
    expect(run).to_be_enabled(timeout=15000)
    page.evaluate("() => {for(let i=0;i<13;i++)document.getElementById('btn-run-benchmarks').click()}")
    before = report(page)
    assert before["accepted"] == 13 and before["summary"]["layout_us"]["median"] == 7.5
    assert page.evaluate("fixture.order") == [0, 1, 1, 0] * 6 + [0, 1]
    page.evaluate("fixture.hash++")
    run.click()
    expect(page.locator("#bench-output")).to_contain_text("hash changed")
    page.evaluate("fixture.hash--; fixture.value = 0")
    run.click()
    after = report(page)
    assert after["rejected"] == 2 and after["samples"] == before["samples"]
    assert page.evaluate("fixture.destroyed") == 15
    page.locator("#bench-clear").press("Enter")
    expect(run).to_be_focused()
    expect(page.locator("#bench-series")).to_be_hidden()
    expect(page.locator("#bench-download")).to_be_disabled()
    page.evaluate("fixture.value = 1")
    run.click()
    reset = report(page)
    assert reset["accepted"] == 1 and reset["rejected"] == 0
    for case, widths in (("[10.243, 10.243]", ["100%", "100%"]),
                         ("[5.1215, 10.243]", ["50%", "100%"]),
                         ("[Number.MAX_VALUE, Number.MAX_VALUE / 4]", ["100%", "25%"])):
        page.locator("#bench-clear").press("Enter")
        page.evaluate("fixture.blends = " + case)
        run.click()
        assert page.locator("#local-blend rect").evaluate_all(
            "els => els.map(el => el.getAttribute('width'))") == widths
    page.close()
    print("Rollover, median, rejection, teardown and clear OK")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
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
        for scalar in (False, True):
            real(browser, base, args.site, scalar, args.output)
        controlled(browser, base)
        browser.close()
        server.shutdown()
