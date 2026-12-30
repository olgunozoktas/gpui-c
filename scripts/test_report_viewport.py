"""Keep report search and keyboard targets visible on short screens."""
from functools import partial
from http.server import ThreadingHTTPServer
import shutil
import threading

from playwright.sync_api import expect, sync_playwright
from test_performance_tabs import Handler, SITE


def visible(page, target):
    # Check the scrollport as well as the viewport. A sticky header can cover
    # a result even when its rectangle intersects both.
    page.evaluate("() => new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve)))")
    geometry = target.evaluate("""el => {
        const rect = el.getBoundingClientRect();
        const list = el.closest("#report-results")?.getBoundingClientRect();
        const top = Math.max(0, list?.top ?? 0);
        const bottom = Math.min(innerHeight, list?.bottom ?? innerHeight);
        const hit = document.elementFromPoint(rect.x + rect.width / 2, rect.y + rect.height / 2);
        return {id:el.dataset.gpuiId, top, bottom, rect:rect.toJSON(), hit:el.contains(hit)};
    }""")
    rect = geometry["rect"]
    assert (geometry["hit"] and rect["top"] >= geometry["top"] - 1
            and rect["bottom"] <= geometry["bottom"] + 1), (page.viewport_size, geometry)


def check(browser, url, width, height):
    page = browser.new_page(viewport={"width": width, "height": height}, reduced_motion="reduce")
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    try:
        page.goto(url)
        search = page.locator("#report-search")
        hits = page.locator("#report-results a")
        search.fill("a")
        expect(search).to_be_focused()
        expect(hits.last).to_be_visible()
        assert hits.count() > 2
        visible(page, search)
        visible(page, hits.first)
        page.keyboard.press("ArrowUp")
        expect(hits.last).to_be_focused()
        visible(page, hits.last)
        page.keyboard.press("Home")
        expect(hits.first).to_be_focused()
        visible(page, hits.first)
        page.set_viewport_size({"width": 480, "height": 280})
        visible(page, hits.first)
        expect(hits.first).to_be_focused()
        page.keyboard.press("End")
        expect(hits.last).to_be_focused()
        visible(page, hits.last)
        page.set_viewport_size({"width": 320, "height": 568})
        visible(page, hits.last)
        page.set_viewport_size({"width": 568, "height": 320})
        visible(page, hits.last)
        page.keyboard.press("ArrowDown")
        expect(search).to_be_focused()
        search.fill("e")
        visible(page, hits.first)
        page.keyboard.press("Escape")
        expect(search).to_be_focused()
        expect(page.locator("#report-results")).to_be_hidden()
        expect(page).to_have_url(url)
        assert not errors, errors
        print("Report viewport passed at", width, height)
    finally:
        page.close()


if __name__ == "__main__":
    handler = partial(Handler, directory=str(SITE))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        url = f"http://127.0.0.1:{server.server_port}/performance/"
        try:
            for width, height in ((568, 320), (320, 568)):
                check(browser, url, width, height)
        finally:
            browser.close()
            server.shutdown()
