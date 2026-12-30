"""Click generated theme controls while the parser is waiting for the main content."""
import argparse
from http.server import ThreadingHTTPServer
from pathlib import Path
import shutil
import threading

from playwright.sync_api import expect, sync_playwright

from serve_static import make_handler


def verify(browser, site, relative, selector, blocked=False):
    document = site / relative
    html = document.read_bytes()
    split = html.index(b"<main")
    assert b"theme.js" in html[:split] and b"</header>" in html[:split]
    finish = threading.Event()
    label = threading.Event()
    partial = blocked and selector == "#theme-toggle"

    class Handler(make_handler(str(site), "/gpui-c/")):
        def log_message(self, *_):
            pass

        def _send_file(self, path, code, head_only):
            if Path(path) != document or head_only:
                return super()._send_file(path, code, head_only)
            self.send_response(code)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(html)))
            self.end_headers()
            offset = 0
            if partial:
                offset = html.index(b">Light</button>", html.index(b'id="theme-toggle"')) + 3
                self.wfile.write(html[:offset])
                self.wfile.flush()
                if not label.wait(timeout=15):
                    return
            self.wfile.write(html[offset:split])
            self.wfile.flush()
            if finish.wait(timeout=20):
                self.wfile.write(html[split:])

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        page = browser.new_page(viewport={"width": 1360, "height": 850})
        page.set_default_timeout(8000)
        errors = []
        page.on("pageerror", lambda error: errors.append(str(error)))
        page.add_init_script("""
            window.themeChanges = [];
            window.addEventListener("gpui-theme", () => {
                themeChanges.push(document.documentElement.dataset.theme);
            });
        """)
        if blocked:
            page.add_init_script("""Storage.prototype.setItem = () => {
                throw new DOMException("Full", "QuotaExceededError");
            }""")
        button = page.locator(selector)

        def state():
            return button.evaluate("""button => [
                document.readyState, document.documentElement.dataset.theme,
                localStorage.getItem("gk-docs-theme"), button.dataset.gpuiTheme,
                window.themeChanges.slice()
            ]""")

        try:
            page.goto(f"http://127.0.0.1:{server.server_port}/gpui-c/{relative}", wait_until="commit")
            button.click()
            early = state()
            if partial:
                label.set()
                expect(button).to_have_text("Dark")
                assert state() == early
            finish.set()
            page.wait_for_load_state("load")
            loaded = state()
            page.evaluate("window.dispatchEvent(new PageTransitionEvent('pageshow', {persisted:true}))")
            assert state() == loaded, "Cached document lost its early choice"
            preview = page.locator("#preview") if selector == "#theme" else None
            if preview is not None:
                assert preview.get_attribute("data-mode") == loaded[1]
            button.click()
            second = state()
            assert not errors, errors
            assert early == ["loading", "light", None if blocked else "light", "light", ["light"]], early
            assert loaded == ["complete", *early[1:]], loaded
            assert second == ["complete", "dark", None if blocked else "dark", "dark", ["light", "dark"]], second
            if preview is not None:
                assert preview.get_attribute("data-mode") == "dark"
                assert button.get_attribute("aria-pressed") == "true"
            else:
                assert button.inner_text() == "Light"
        finally:
            label.set()
            finish.set()
            page.close()
            server.shutdown()


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--site-dir", type=Path, default=Path(__file__).resolve().parents[1] / "_site")
    site = parser.parse_args().site_dir.resolve()
    failures = []
    with sync_playwright() as p:
        browser = p.chromium.launch(executable_path=shutil.which("chromium"))
        for path, selector in [("index.html", "#theme-toggle"), ("ui/account.html", "#theme")]:
            try:
                verify(browser, site, path, selector)
                verify(browser, site, path, selector, blocked=True)
            except AssertionError as error:
                failures.append(f"{path} {error}")
        browser.close()
    assert not failures, failures
    print("Theme changes during streamed HTML loading passed on both sites")
