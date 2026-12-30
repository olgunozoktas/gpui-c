"""Measure cold JavaScript response bodies for two local Pages trees."""
import argparse
from http.server import ThreadingHTTPServer
import json
from pathlib import Path
import shutil
import threading

from playwright.sync_api import expect, sync_playwright
from serve_static import make_handler


def measure(browser, root):
    class Handler(make_handler(str(root), "/gpui-c/")):
        def log_message(self, *_):
            pass

    results = {}
    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            for route in ("performance/#worker-pairs", "api/", "performance/#bench-live", "components/button/"):
                page = browser.new_page()
                errors = []
                page.on("pageerror", lambda e: errors.append(str(e)))
                page.on("requestfailed", lambda req: errors.append(req.url))
                page.goto(f"http://127.0.0.1:{server.server_port}/gpui-c/{route}")
                if route.endswith("#bench-live"):
                    expect(page.locator("#pair-run")).to_be_enabled(timeout=15000)
                elif route.startswith("components/"):
                    page.wait_for_function("() => !!window.__gpuiDocs?.instance")
                elif route.startswith("performance"):
                    expect(page.locator("#perf-tab-web")).to_have_attribute("aria-selected", "true")
                else:
                    expect(page.locator("#theme-toggle")).to_have_attribute("data-gpui-component", "button")
                rows = page.evaluate("""() => performance.getEntriesByType('resource')
                  .map(r => [new URL(r.name).pathname.slice('/gpui-c/'.length), r.decodedBodySize])
                  .filter(([path]) => path.endsWith('.js')).sort()""")
                assert not errors and rows and len(dict(rows)) == len(rows), (errors, rows)
                for path, size in rows:
                    assert size > 0 and (root / path).stat().st_size == size, (route, path, size)
                results[route] = dict(rows)
                page.close()
        finally:
            server.shutdown()
    return results


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    args = parser.parse_args()
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        report = {"chromium": browser.version, "unit": "decoded JS bytes", "coldContextsPerRoute": 3}
        for key in ("before", "after"):
            runs = [measure(browser, getattr(args, key)) for _ in range(report["coldContextsPerRoute"])]
            assert all(run == runs[0] for run in runs)
            report[key] = runs[0]
        browser.close()
        print(json.dumps(report, indent=2))
