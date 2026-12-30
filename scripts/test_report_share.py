"""Check report links after scrolling without following a new fragment."""
import shutil
import threading
from functools import partial
from http.server import ThreadingHTTPServer

from playwright.sync_api import expect, sync_playwright
from test_performance_tabs import Handler, SITE, check_selection


def check(browser, url, width, height):
    touch = width < 900
    page = browser.new_page(viewport={"width": width, "height": height}, has_touch=touch,
                            reduced_motion="reduce", permissions=["clipboard-read", "clipboard-write"])
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    variant = "auto" if touch else "scalar"
    start = url + f"?extra=discard&variant={variant}#inventory-profile"
    page.goto(start)
    check_selection(page, "web")
    expect(page.locator("#inventory-profile")).to_be_in_viewport()
    history = page.evaluate("[history.length, history.state]")
    share = page.locator("#report-share")
    manual = page.locator("#report-url")

    for fallback in (False, True):
        if fallback:
            page.evaluate("Object.defineProperty(navigator, 'clipboard', {value: undefined})")
        for fragment in ("#table-cells", "#inventory-profile"):
            # Move the viewport without changing the URL or focusing the heading.
            heading = page.locator(fragment)
            heading.evaluate("el => el.scrollIntoView({block: 'start', behavior: 'instant'})")
            expect(heading).to_be_in_viewport()
            expected = url + f"?variant={variant}" + fragment
            if not fallback:
                page.evaluate("navigator.clipboard.writeText('')")
            if touch:
                share.tap()
            else:
                share.click()
            if fallback:
                expect(manual).to_be_visible()
                expect(manual).to_have_value(expected)
                expect(manual).to_have_js_property("readOnly", True)
                manual.press("Escape")
                expect(manual).to_be_hidden()
            else:
                expect(page.locator("#report-status")).to_have_text("Link copied · " + heading.inner_text())
                expect(page.locator("#report-status")).to_have_attribute("data-copied", fragment[1:])
                toast = page.locator("#report-status").bounding_box()
                toolbar = page.locator("#report-finder").bounding_box()
                assert toast["y"] >= toolbar["y"] + toolbar["height"], (toast, toolbar)
                assert abs(toast["y"] + toast["height"] - (height - 16)) <= 1, toast
                assert 0 <= toast["x"] and toast["x"] + toast["width"] <= width, toast
                copied = page.evaluate("navigator.clipboard.readText()")
                assert copied == expected, (width, copied, expected)
            expect(page).to_have_url(start)
            assert page.evaluate("[history.length, history.state]") == history
            check_selection(page, "web")
    # Every searchable report, including the two Zed figures and short
    # final sections, must round-trip through the real navigation handler.
    page.evaluate("""() => {
      const tabs = document.getElementById('perf-tabs');
      for (const target of document.querySelectorAll('.perf-panel h2[id], #desktop, #upstream')) {
        tabs.dispatchEvent(new CustomEvent("gpui-report", {detail:target.id}));
        if (target.getBoundingClientRect().top < document.getElementById("report-finder").getBoundingClientRect().bottom)
          throw Error("covered heading " + target.id);
        document.getElementById("report-share").click();
        const manual = document.getElementById("report-url");
        if (manual.hidden || new URL(manual.value).hash !== "#" + target.id)
          throw Error("wrong report " + target.id);
        manual.dispatchEvent(new KeyboardEvent("keydown", {key:"Escape", bubbles:true}));
      }
    }""")
    page.goto(url + "?variant=unknown&note=discard#unrecognized")
    check_selection(page, "desktop")
    page.evaluate("Object.defineProperty(navigator, 'clipboard', {value: undefined})")
    share.click()
    expect(manual).to_have_value(url + "#bench-desktop")
    assert not errors, errors
    page.close()
    print("Scrolled report sharing passed at", width)


if __name__ == "__main__":
    handler = partial(Handler, directory=str(SITE))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        url = f"http://127.0.0.1:{server.server_port}/performance/"
        for width, height in ((1360, 800), (320, 800), (390, 760), (640, 360)):
            check(browser, url, width, height)
        browser.close()
        server.shutdown()
