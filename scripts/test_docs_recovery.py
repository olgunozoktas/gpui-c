"""Check real HTTP 404 responses under the configured Pages project path."""
import argparse
from http.server import ThreadingHTTPServer
from pathlib import Path
import shutil
import threading

from playwright.sync_api import expect, sync_playwright
from serve_static import make_handler


def check(browser, base, width, route, javascript):
    page = browser.new_page(viewport={"width": width, "height": 820}, java_script_enabled=javascript)
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))

    def check_response(response):
        if response.status >= 400 and response.url != base + route:
            errors.append(response.url)

    if not javascript:
        page.on("request", lambda req: errors.append(req.url) if "/wasm/" in req.url else None)
    page.on("response", check_response)
    page.on("requestfailed", lambda r: errors.append(r.url))
    response = page.goto(base + route)
    assert response.status == 404 and page.url == base + route
    assert not errors, errors
    expect(page.locator(".sidebar")).to_have_css("position", "fixed" if width <= 900 else "sticky")
    expect(page.locator("meta[name=robots]")).to_have_attribute("content", "noindex")
    expect(page.locator('link[rel=canonical], [aria-current="page"]')).to_have_count(0)
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    assert page.evaluate("base => [...document.links].every(a => a.href.startsWith(base))", base)
    links = page.locator(".recovery nav a")
    expect(links).to_have_count(4)
    assert links.evaluate_all("""items => new Set(items.map(a => a.dataset.gpuiId)).size === 4 &&
        items.every(a => a.dataset.gpuiAction === "navigate" && a.offsetHeight >= 44 &&
          JSON.parse(a.dataset.gpuiState).disabled === false)""")
    if javascript:
        page.locator("#theme-toggle").click()
        expect(page.locator("html")).to_have_attribute("data-theme", "light")
        if width <= 900:
            page.locator("#menu-toggle").click()
            expect(page.locator("#sidebar")).to_be_visible()
            page.keyboard.press("Escape")
        page.locator("#site-search").fill("android")
        result = page.locator("#search-results a").first
        expect(result).to_be_visible()
        assert result.evaluate("a => a.href") == base + "platforms/android/"
        result.press("Enter")
        expect(page).to_have_url(base + "platforms/android/")
    else:
        page.locator('[data-gpui-id="recovery-home"]').click()
        expect(page).to_have_url(base)
    assert not errors, errors
    print(width, route, "JS" if javascript else "no JS", "OK")
    page.close()


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--site-dir", default=Path(__file__).resolve().parents[1] / "_site")
    parser.add_argument("--base-path", default="/gpui-c/")
    args = parser.parse_args()

    prefix = args.base_path.strip("/")
    args.base_path = f"/{prefix}/" if prefix else "/"

    class Handler(make_handler(str(args.site_dir), args.base_path)):
        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        base = f"http://127.0.0.1:{server.server_port}{args.base_path}"
        check(browser, base, 1360, "retired", True)
        check(browser, base, 1360, "components/retired/", True)
        check(browser, base, 900, "components/old/demo/", True)
        check(browser, base, 390, "platforms/old/guide.html?from=index", True)
        check(browser, base, 320, "old/platforms/missing/", False)
        browser.close()
        server.shutdown()
