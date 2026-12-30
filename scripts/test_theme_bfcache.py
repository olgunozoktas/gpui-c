"""Verify theme fallback on a real Chromium back/forward cache restore."""
import argparse
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import re
import shutil
import threading

from playwright.sync_api import expect, sync_playwright


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *_):
        pass


def counter(record, mode):
    match = re.fullmatch(mode + r"@missing#([1-9][0-9]*)", record or "")
    assert match, f"Expected a versioned {mode} session record, got {record!r}"
    return int(match[1])


def check(browser, base, newer_session, seed):
    context = browser.new_context()
    page = context.new_page()
    errors = []
    page.on("pageerror", lambda exc: errors.append(str(exc)))
    # The first page can read both stores but cannot save. On the second
    # page only session storage has recovered. Keep normal browser reads.
    page.add_init_script("""(() => {
        const key = "gk-docs-theme";
        const first = location.pathname.endsWith("/api/");
        const write = Storage.prototype.setItem;
        Storage.prototype.setItem = function(k, v) {
            if (k === key && (first || this === localStorage))
                throw new DOMException("Full", "QuotaExceededError");
            return write.call(this, k, v);
        };
        window.themePageShows = [];
        addEventListener("pageshow", event => {
            if (event.isTrusted) window.themePageShows.push(event.persisted);
        });
    })()""")
    try:
        start = base + "api/"
        if seed is not None:
            page.goto(base + "ui/account.html")
            page.evaluate("seed => sessionStorage.setItem('gk-docs-theme', seed)", seed)
        page.goto(start)
        root = page.locator("html")
        toggle = page.locator("#theme-toggle")
        expect(root).to_have_attribute("data-theme", "dark")
        toggle.click()
        expect(root).to_have_attribute("data-theme", "light")
        assert page.evaluate("localStorage.getItem('gk-docs-theme')") is None
        original = page.evaluate("sessionStorage.getItem('gk-docs-theme')")
        assert original == seed

        page.goto(base + "ui/account.html")
        expect(root).to_have_attribute("data-theme", "dark")
        if newer_session:
            # Return to the same theme and persistent baseline. The write
            # counter must distinguish this choice from an untouched seed.
            theme = page.locator("#theme")
            theme.click()
            expect(root).to_have_attribute("data-theme", "light")
            intermediate = page.evaluate("sessionStorage.getItem('gk-docs-theme')")
            theme.click()
            expect(page.locator("#preview")).to_have_attribute("data-mode", "dark")
        saved = page.evaluate("sessionStorage.getItem('gk-docs-theme')")
        if not newer_session:
            assert saved == original

        page.go_back(wait_until="commit")
        expect(page).to_have_url(start)
        shows = page.evaluate("""async () => {
            if (window.themePageShows.length < 2 && document.readyState !== "complete")
                await new Promise(resolve => addEventListener("pageshow", resolve, {once:true}));
            await new Promise(resolve => requestAnimationFrame(resolve));
            return window.themePageShows;
        }""")
        assert shows == [False, True], f"Expected a real BFCache restore, got pageshow.persisted={shows}"
        assert page.evaluate("sessionStorage.getItem('gk-docs-theme')") == saved
        assert page.evaluate("localStorage.getItem('gk-docs-theme')") is None
        expected = "dark" if newer_session else "light"
        actual = root.get_attribute("data-theme")
        print(f"seed={seed}, pageshow.persisted={shows}, newer_session={newer_session}, restored={actual}", flush=True)
        assert actual == expected, f"Expected {expected} after BFCache restore, got {actual}"
        if newer_session:
            previous = counter(seed, "dark") if seed and "#" in seed else 0
            assert previous < counter(intermediate, "light") < counter(saved, "dark"), (
                seed, intermediate, saved)
        expect(toggle).to_have_attribute("data-gpui-theme", expected)
        expect(toggle).to_have_text("Light" if expected == "dark" else "Dark")
        assert not errors, errors
    finally:
        context.close()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--site-dir", type=Path, default=Path(__file__).resolve().parents[1] / "_site")
    args = parser.parse_args()
    # Serve normal cacheable documents. Playwright disables BFCache by default.
    handler = partial(Handler, directory=str(args.site_dir))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"),
                                     ignore_default_args=["--disable-back-forward-cache"])
        try:
            for seed in ("dark@missing", "dark@missing#7", "dark", None):
                for newer in (False, True):
                    check(browser, f"http://127.0.0.1:{server.server_port}/", newer, seed)
        finally:
            browser.close()
            server.shutdown()
