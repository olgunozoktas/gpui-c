"""Verify report result identity, immediate agent metadata and keyboard behavior."""
from functools import partial
from http.server import ThreadingHTTPServer
import shutil
import threading
from uuid import uuid4

from playwright.sync_api import expect, sync_playwright
from test_performance_tabs import Handler, SITE


def check(browser, url, mobile):
    width = 320 if mobile else 1360
    page = browser.new_page(viewport={"width": width, "height": 800}, has_touch=mobile,
                            is_mobile=mobile, reduced_motion="reduce")
    page.set_default_timeout(6000)
    errors, requests = [], []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.on("request", lambda request: requests.append(request.url))
    search = page.locator("#report-search")
    results = page.locator("#report-results")
    hits = results.get_by_role("link")
    try:
        page.goto(url)
        if mobile:
            search.tap()
        else:
            search.click()

        # Several inbox reports precede the exact ID in document order.
        # Check the links before a MutationObserver has a chance to populate them.
        assert search.evaluate("""input => {
            input.value = "inbox";
            input.dispatchEvent(new Event("input", {bubbles:true}));
            const hits = [...document.querySelectorAll("#report-results a")];
            return hits.length > 1 && hits[0].hash === "#inbox" &&
                hits.some(hit => hit.hash === "#inbox-layout") &&
                hits.every(hit => hit.dataset.gpuiId === "report-hit-" + hit.hash.slice(1) &&
                    hit.dataset.gpuiAction === "navigate" &&
                    JSON.parse(hit.dataset.gpuiActions).includes("navigate") &&
                    JSON.parse(hit.dataset.gpuiState).disabled === false);
        }"""), "Report links missing synchronous metadata or exact-ID priority"
        original = results.evaluate_handle("list => Array.from(list.children)")
        for query in (" INBOX  ", "InBox!!", "__inbox__"):
            search.fill(query)
            assert results.evaluate("""(list, before) => list.children.length === before.length &&
                before.every((hit, index) => hit === list.children[index])""", original)
        original.dispose()

        stale = hits.first.element_handle()
        search.fill("task")
        expect(hits.first).to_be_visible()
        assert stale.evaluate("""el => {
            if (el.isConnected) return false;
            el.click();
            return true;
        }""")
        stale.dispose()
        expect(page).to_have_url(url)
        expect(search).to_have_value("task")
        expect(search).to_be_focused()
        expect(results).to_be_visible()

        search.press("ArrowDown")
        expect(hits.first).to_be_focused()
        for key, target in (("End", hits.last), ("Home", hits.first)):
            page.keyboard.press(key)
            expect(target).to_be_focused()
            expect(target).to_be_in_viewport()
        dismissed = hits.first.element_handle()
        page.keyboard.press("Escape")
        expect(results).to_be_hidden()
        dismissed.evaluate("el => el.click()")
        dismissed.dispose()
        expect(search).to_be_focused()
        expect(search).to_have_value("")
        expect(page.locator("#report-status")).to_be_empty()
        expect(page).to_have_url(url)

        token = uuid4().hex
        search.fill(token)
        expect(page.locator("#report-status")).to_contain_text("No matches")
        assert search.evaluate("""input => {
            const query = input.value;
            return query && !location.href.includes(query) &&
                !JSON.stringify([history.state, localStorage, sessionStorage]).includes(query) &&
                !Array.from(document.querySelectorAll("*")).some(el =>
                    Array.from(el.attributes).some(attr => attr.value.includes(query)));
        }"""), "Report query leaked"
        search.press("Escape")
        assert not any(token in request or "/wasm/" in request or ".wasm" in request
                       or "/performance/live.js" in request for request in requests)

        # The same ID must still work through a live link after dismissal.
        search.fill("inbox")
        expect(hits.first).to_have_attribute("href", "#inbox")
        if mobile:
            hits.first.tap()
        else:
            search.press("Enter")
        expect(page).to_have_url(url + "#inbox")
        expect(page.locator("#inbox")).to_be_focused()
        expect(results).to_be_hidden()
        assert not errors, errors
        print("Report updates passed at", width)
    finally:
        page.close()


if __name__ == "__main__":
    handler = partial(Handler, directory=str(SITE))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            url = f"http://127.0.0.1:{server.server_port}/performance/"
            for mobile in (True, False):
                check(browser, url, mobile)
            browser.close()
        finally:
            server.shutdown()
