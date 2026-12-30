"""Exercise Pages project paths when a previous release is still cached."""
from base64 import b64encode
from hashlib import sha384
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import shutil
import sys
import threading

from playwright.sync_api import sync_playwright

site = Path(sys.argv[2]) if len(sys.argv) > 2 else Path(__file__).resolve().parents[1] / "_site"
entries = ("platforms/previews.js", "platforms/catalog.css", "performance/finder.css", "performance/finder.js", "performance/pairs.js", "performance/live.js", "ui/theme.js", "ui/docs.js", "ui/docs.css", "assets/styles.css", "assets/docs-app.js", "assets/theme.js",
           "wasm/gpui-c.js", "wasm/manifest.json", "wasm/gpui-c-scalar.wasm",
           "wasm/gpui-c-simd128.wasm")


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        if not self.path.startswith("/gpui-c/"):
            return self.send_error(404)
        self.path = self.path[len("/gpui-c"):]
        if self.path[1:] in entries:
            # An unversioned URL may still resolve to the previous release.
            old = Path(sys.argv[1]) / self.path[1:] if len(sys.argv) > 1 else None
            self.send_response(200)
            self.send_header("Content-Type", self.guess_type(self.path))
            self.end_headers()
            self.wfile.write(old.read_bytes() if old and old.exists() else b"/* cached release */")
            return
        self.directory = str(site)
        super().do_GET()


def check(browser, base):
    page = browser.new_page(viewport={"width": 1360, "height": 850})
    errors = []
    page.on("console", lambda msg: errors.append(msg.text) if msg.type == "error" else None)
    page.on("pageerror", lambda err: errors.append(str(err)))
    for route in ("", "platforms/android/", "platforms/design/", "components/button/?variant=scalar", "performance/#bench-live", "ui-kit/"):
        page.goto(base + route)
        pos = page.locator(".sidebar").evaluate("el => getComputedStyle(el).position")
        print(route or "home", pos, errors, flush=True)
        assert pos == "sticky" and not errors
        theme = page.locator("html").get_attribute("data-theme")
        page.locator("#theme-toggle").click()
        assert page.locator("html").get_attribute("data-theme") != theme
        if route == "platforms/android/":
            for path in ("platforms/catalog.css", "platforms/previews.js", "assets/docs-app.js"):
                raw = sha384((site / path).read_bytes()).digest()
                target = base + path + "?v=" + raw.hex()[:24]
                assert page.evaluate("""url => [...document.querySelectorAll('script[src],link[rel=stylesheet]')]
                    .find(el => (el.src || el.href) === url)?.integrity""", target) == "sha384-" + b64encode(raw).decode()
            page.locator("#native-filter").fill("gpui_kit_button")
            assert page.locator("#components [data-native-id]:visible").count() == 1
            card = page.locator('[data-native-id="button"]')
            assert card.get_attribute("data-gpui-theme") == page.locator("html").get_attribute("data-theme")
            assert card.locator("img").evaluate("async img => {await img.decode(); return img.naturalWidth}") == 760
        if route == "ui-kit/":
            page.wait_for_selector("#kit-demo canvas", timeout=15000)
        elif not route or route.startswith(("components/", "performance/")):
            page.wait_for_function("window.__gpuiDocs?.instance", timeout=15000)
        if route == "performance/#bench-live":
            page.locator("#pair-run").click()
            page.locator("#pair-result").wait_for(state="visible", timeout=20000)
        assert not errors, errors
    page.goto(base + "ui/account.html")
    page.locator("#theme").click()
    assert page.locator("#preview").get_attribute("data-mode") == page.locator("html").get_attribute("data-theme")
    assert not errors, errors
    print("ui/account.html verified with stale unversioned assets")
    page.close()


if __name__ == "__main__":
    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        check(browser, f"http://127.0.0.1:{server.server_port}/gpui-c/")
        browser.close()
        server.shutdown()
