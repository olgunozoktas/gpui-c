"""Check gallery Reset and instrument isolated showcase traces across remounts."""
from pathlib import Path
import shutil
import threading
from http.server import ThreadingHTTPServer

from playwright.sync_api import expect, sync_playwright
from serve_static import make_handler


def check(browser, url, width, variant):
    page = browser.new_page(viewport={"width":width, "height":820})
    page.set_default_timeout(10000)
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.goto(url + "ui-kit/?variant=" + variant)
    host = page.locator("#kit-demo")
    dark = host.locator('[data-gpui-key="dark"]')
    expect(dark).to_be_checked()
    page.locator("#theme-toggle").click()
    expect(dark).not_to_be_checked()
    dark.check()
    expect(dark).to_be_checked()
    host.locator('[data-gpui-action="reset"]').first.click()
    expect(dark).not_to_be_checked()
    expect(host.locator(".gk-panel")).to_have_attribute("data-mode", "light")
    page.goto(url + "showcase/?variant=" + variant)
    page.wait_for_function("() => window.__gpuiDocs?.instance")
    results = []
    for iteration in range(2):
        if iteration:
            page.evaluate("window.oldInstance = window.__gpuiDocs.instance")
            page.locator("#variant-toggle").click()
            page.wait_for_function("() => window.__gpuiDocs?.instance && window.oldInstance !== window.__gpuiDocs.instance")
            assert page.evaluate("window.__gpuiDocs.instance.sceneId") == 2
        else:
            page.locator('[data-scene-tab="2"]').click()
        page.evaluate("""() => {
          const rt = window.__gpuiDocs.runtime, ex = rt.exports;
          const stats = window.traceStats = {creates:0, destroys:0, runs:0};
          rt.exports = Object.create(ex, Object.fromEntries(
            [['create','creates'], ['destroy','destroys'], ['run_parity_trace','runs']].map(([fn,key]) => {
              const name = 'gpui_web_' + fn;
              return [name, {value(...args) {
                stats[key]++;
                if (fn === 'create' && stats.full) return 0;
                if (fn !== 'create' && args[0] === window.__gpuiDocs.instance.handle)
                  throw Error('trace touched live handle');
                return ex[name](...args);
              }}];
            })));
        }""")
        button = page.locator("#btn-run-parity")
        button.click()
        output = page.locator("#parity-output")
        expect(output).to_contain_text("rc=0 | samples=40")
        stats = page.evaluate("window.traceStats")
        assert stats == dict(creates=1, destroys=1, runs=1), stats
        assert page.evaluate("""() => {
          const inst = window.__gpuiDocs.instance;
          return inst.sceneId === 2 && inst.getPropI32(1) === 0;
        }""")
        results.append(output.inner_text())
        page.evaluate("window.traceStats.full = true")
        button.click()
        expect(output).to_contain_text("No free WASM instance")
        assert page.evaluate("window.traceStats") == dict(full=True, creates=2, destroys=1, runs=1)
    assert results[0] == results[1], results
    assert not errors, errors
    print(width, variant, results[0])
    page.close()


if __name__ == "__main__":
    class Handler(make_handler(str(Path(__file__).resolve().parents[1] / "_site"), "/gpui-c/")):
        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = p.chromium.launch(executable_path=shutil.which("chromium"))
        for width, variant in ((390, "scalar"), (1360, "auto")):
            check(browser, f"http://127.0.0.1:{server.server_port}/gpui-c/", width, variant)
        browser.close()
        server.shutdown()
