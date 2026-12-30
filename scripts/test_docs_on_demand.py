"""Delay or reject dependencies of the local lab without losing recorded reports."""
from http.server import ThreadingHTTPServer
from pathlib import Path
import shutil
import threading
from urllib.parse import urlsplit

from playwright.sync_api import expect, sync_playwright
from serve_static import make_handler


def check(browser, base, asset, fail):
    page = browser.new_page()
    pending = []
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    page.add_init_script("""window.readyCount = 0;
        document.addEventListener("gpui-benchmark-ready", () => window.readyCount++);""")
    page.route(lambda url: urlsplit(url).path.endswith(asset), lambda route: pending.append(route))
    page.goto(base + "performance/#worker-pairs")
    expect(page.locator("#worker-pairs")).to_be_in_viewport()
    assert not pending
    live = page.locator("#perf-tab-live")
    desktop = page.locator("#perf-tab-desktop")
    with page.expect_request(lambda r: urlsplit(r.url).path.endswith(asset)):
        live.click()
    expect(page.locator("#variant-toggle")).to_be_disabled()
    desktop.click()
    page.locator("#theme-toggle").click()
    live.click()
    assert len(pending) == 1
    if fail:
        pending[0].abort()
        expect(page.locator("#demo-error")).to_be_visible()
        expect(page.locator("#pair-run")).to_be_disabled()
        expect(page.locator("#btn-run-benchmarks")).to_be_disabled()
        assert page.evaluate("window.readyCount") == 0
    else:
        pending[0].continue_()
        expect(page.locator("#pair-run")).to_be_enabled(timeout=15000)
        expect(page.locator("#btn-run-benchmarks")).to_be_enabled()
        assert page.evaluate("window.readyCount") == 1
        page.wait_for_function("() => window.__gpuiDocs.instance.getPropI32(1) === 0")
    desktop.click()
    expect(page.locator("#perf-panel-desktop")).to_be_visible()
    expect(page.locator("html")).to_have_attribute("data-theme", "light")
    assert len(pending) == 1 and not errors, errors
    page.close()
    print(asset, "failed" if fail else "delayed", "OK", flush=True)


if __name__ == "__main__":
    class Handler(make_handler(str(Path(__file__).resolve().parents[1] / "_site"), "/gpui-c/")):
        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        for asset in ("/performance/live.js", "/wasm/gpui-c.js"):
            for fail in (False, True):
                check(browser, f"http://127.0.0.1:{server.server_port}/gpui-c/", asset, fail)
        browser.close()
        server.shutdown()
