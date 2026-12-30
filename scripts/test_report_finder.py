"""Exercise local report search, navigation and sharing on the generated site."""
import re
import shutil
import threading
from functools import partial
from http.server import ThreadingHTTPServer

from playwright.sync_api import expect, sync_playwright
from test_performance_tabs import Handler, SITE, check_selection


def check(browser, url, touch):
    width = 320 if touch else 1360
    page = browser.new_page(viewport={"width": width, "height": 800}, has_touch=touch,
                            reduced_motion="reduce", permissions=["clipboard-read", "clipboard-write"])
    errors, requests = [], []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.on("request", lambda request: requests.append(request.url))
    start = url + "#combobox"
    destination = url + "#inventory-profile"
    page.goto(start)
    check_selection(page, "kit")
    search = page.locator("#report-search")
    share = page.locator("#report-share")
    results = page.locator("#report-results")
    links = results.get_by_role("link")
    status = page.locator("#report-status")
    for control in (search, share):
        expect(control).to_have_accessible_name(re.compile(r"\S"))
        expect(control).to_have_attribute("data-gpui-id", re.compile(r"\S"))

    if touch:
        search.tap()
    search.fill("zed window latency")
    expect(links.first).to_have_attribute("href", "#desktop")
    expect(links.first).to_have_attribute("data-gpui-id", "report-hit-desktop")
    expect(links.first).to_have_attribute("data-gpui-action", "navigate")
    search.press("ArrowDown")
    expect(links.first).to_be_focused()
    links.first.press("ArrowUp")
    expect(search).to_be_focused()
    search.fill("dashboard")
    expect(links.nth(1)).to_be_visible()
    search.press("Escape")
    expect(results).to_be_hidden()
    expect(search).to_be_focused()

    search.fill("unmatched-report-probe")
    expect(links).to_have_count(0)
    expect(status).to_have_text(re.compile(r"no |\b0\b", re.I))
    expect(page).to_have_url(start)
    assert page.evaluate("""() => {
        const probe = document.querySelector('#report-search').value;
        return ![...document.querySelectorAll('*')].some(el =>
            [...el.attributes].some(attr => attr.value.includes(probe))) &&
            !JSON.stringify([history.state, localStorage, sessionStorage]).includes(probe);
    }""")

    search.fill("distant jump")
    expect(links).to_have_count(1)
    expect(status).to_contain_text(re.compile(r"\b1\b"))
    expect(links.first).to_have_attribute("href", "#inventory-profile")
    if touch:
        links.first.tap()
    else:
        search.press("Enter")
    expect(page).to_have_url(destination)
    check_selection(page, "web")
    heading = page.locator("#inventory-profile")
    expect(heading).to_be_focused()
    expect(heading).to_be_in_viewport()

    # Clear the clipboard so one viewport cannot pass using the previous copy.
    page.evaluate("navigator.clipboard.writeText('')")
    if touch:
        share.tap()
    else:
        share.press("Enter")
    page.wait_for_function("async url => await navigator.clipboard.readText() === url",
                           arg=destination, timeout=5000)
    page.go_back()
    expect(page).to_have_url(start)
    check_selection(page, "kit")
    page.go_forward()
    expect(page).to_have_url(destination)
    check_selection(page, "web")
    # Clipboard permission may be absent in embedded browsers.
    page.evaluate("Object.defineProperty(navigator, 'clipboard', {value: undefined})")
    share.click()
    manual = page.locator("#report-url")
    expect(manual).to_be_visible()
    expect(manual).to_have_value(destination)
    manual.press("Escape")
    expect(manual).to_be_hidden()
    assert not any("/wasm/" in req or ".wasm" in req or "/performance/live.js" in req
                   or "unmatched-report-probe" in req for req in requests)
    assert not errors, errors
    page.close()
    print("Report finder passed at", width)


def check_without_js(browser, url):
    page = browser.new_page(java_script_enabled=False)
    page.goto(url)
    for control in ("#report-search", "#report-share"):
        expect(page.locator(control)).to_be_hidden()
    page.locator('a[href="#combobox"]').first.click()
    expect(page).to_have_url(url + "#combobox")
    expect(page.locator("#combobox")).to_be_in_viewport()
    expect(page.locator("#inventory-profile")).to_be_visible()
    page.close()


if __name__ == "__main__":
    handler = partial(Handler, directory=str(SITE))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        url = f"http://127.0.0.1:{server.server_port}/performance/"
        for touch in (False, True):
            check(browser, url, touch)
        check_without_js(browser, url)
        browser.close()
        server.shutdown()
