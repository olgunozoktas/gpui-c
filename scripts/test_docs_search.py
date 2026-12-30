"""Exercise the generated documentation search under the Pages project path."""
import argparse
from http.server import ThreadingHTTPServer
from pathlib import Path
import shutil
import threading

from playwright.sync_api import expect, sync_playwright
from serve_static import make_handler


def check(browser, base, width, height):
    page = browser.new_page(viewport={"width": width, "height": height})
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.goto(base + "platforms/android/")
    search = page.get_by_role("searchbox", name="Search documentation")
    results = page.locator("#search-results")
    links = results.get_by_role("link")
    status = page.locator("#search-status")

    for query, slug in (("Button", "button"), ("GPUI_KIT_BUTTON", "button"),
                        ("DataTable", "data-table"), ("data table", "data-table"),
                        ("data_table", "data-table"), ("data-table", "data-table")):
        search.fill(query)
        expect(links.first).to_have_attribute("data-gpui-id", "search-hit-" + slug)
        expect(links.first).to_have_attribute("data-gpui-action", "navigate")
        assert links.first.evaluate("a => a.href") == base + "components/" + slug + "/"

    search.fill("unmatched-search-probe")
    expect(status).to_have_text("No matches")
    expect(links).to_have_count(0)
    expect(search).to_have_attribute("data-gpui-id", "docs-search")
    expect(search).to_have_attribute("data-gpui-action", "set")
    assert search.evaluate("""el => JSON.parse(el.dataset.gpuiState).filled === true &&
        !JSON.stringify(el.dataset).includes(el.value)""")

    search.fill("a")
    expect(links).to_have_count(10)
    assert results.evaluate("""el => {
        const r = el.getBoundingClientRect();
        return r.left >= 0 && r.right <= innerWidth && r.top >= 0 && r.bottom <= innerHeight;
    }""")
    page.keyboard.press("ArrowDown")
    expect(links.first).to_be_focused()
    page.keyboard.press("ArrowDown")
    expect(links.nth(1)).to_be_focused()
    page.keyboard.press("ArrowUp")
    expect(links.first).to_be_focused()
    page.keyboard.press("Escape")
    expect(results).to_be_hidden()
    expect(search).to_be_focused()
    expect(search).to_have_value("a")
    page.keyboard.press("ArrowUp")
    expect(links.last).to_be_focused()
    expect(links.last).to_be_in_viewport()
    destination = links.last.evaluate("a => a.href")
    page.keyboard.press("Enter")
    expect(page).to_have_url(destination)

    search.fill("data table")
    expect(links.first).to_have_attribute("data-gpui-id", "search-hit-data-table")
    expect(search).to_be_focused()
    page.keyboard.press("Enter")
    expect(page).to_have_url(base + "components/data-table/")
    assert not errors, errors
    page.close()
    print(f"Docs search {width}x{height} OK")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--site-dir", default=Path(__file__).resolve().parents[1] / "_site")
    parser.add_argument("--base-path", default="/gpui-c/")
    args = parser.parse_args()
    prefix = args.base_path.strip("/")
    base_path = f"/{prefix}/" if prefix else "/"

    class Handler(make_handler(str(args.site_dir), base_path)):
        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        base = f"http://127.0.0.1:{server.server_port}{base_path}"
        check(browser, base, 1360, 850)
        check(browser, base, 320, 400)
        browser.close()
        server.shutdown()
