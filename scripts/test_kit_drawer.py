"""Exercise the generated UI Kit mobile drawer over live account controls."""
import argparse
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import shutil
import threading

from playwright.sync_api import expect, sync_playwright


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *_):
        pass


def check(browser, url, touch):
    mobile = {"width": 390, "height": 900}
    page = browser.new_page(viewport=mobile, is_mobile=touch, has_touch=touch, reduced_motion="reduce")
    page.set_default_timeout(5000)
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    menu = page.locator("#menu")
    sidebar = page.locator("#sidebar")
    dismiss = page.locator("#dismiss-menu")
    reveal = page.locator('#preview [data-gpui-part="reveal"]')

    def state(opened, desktop=False):
        expect(menu).to_have_attribute("aria-expanded", str(opened).lower())
        expect(menu).to_have_attribute("data-gpui-id", identity)
        expect(menu).to_have_attribute("data-gpui-action", "activate")
        page.wait_for_function("""open => {
            const state = JSON.parse(document.querySelector("#menu").dataset.gpuiState || "{}");
            return state.expanded === open && state.disabled === false;
        }""", arg=opened)
        expect(menu).to_be_visible(visible=not desktop)
        expect(sidebar).to_be_visible(visible=opened or desktop)
        expect(dismiss).to_be_visible(visible=opened)
        expect(dismiss).to_have_attribute("data-gpui-id", "docs-dismiss-menu")
        expect(dismiss).to_have_attribute("data-gpui-action", "dismiss")
        expect(dismiss).to_have_attribute("data-gpui-actions", '["dismiss"]')

    def activate(control):
        if touch:
            control.tap()
        else:
            control.click()

    def open_menu(href="account.html"):
        activate(menu)
        state(True)
        target = sidebar.locator(f'a[href="{href}"]')
        expect(target).to_be_focused()
        expect(target).to_be_in_viewport()

    try:
        page.goto(url + "account.html")
        expect(reveal).to_be_visible()
        identity = menu.get_attribute("data-gpui-id")
        assert identity
        state(False)
        # Pick a real point in the exposed strip over the password toggle.
        point = reveal.evaluate("""button => {
            button.scrollIntoView({block:"center", behavior:"instant"});
            const rect = button.getBoundingClientRect();
            const x = Math.floor(rect.right - 8), y = Math.floor(rect.top + rect.height / 2);
            if (!button.contains(document.elementFromPoint(x,y))) throw Error("Preview target obscured");
            window.previewClicks = 0;
            document.querySelector("#preview").addEventListener("click", () => ++window.previewClicks, true);
            return [x, y];
        }""")
        open_menu()
        assert dismiss.evaluate("(el, [x,y]) => el.contains(document.elementFromPoint(x,y))", point)
        if touch:
            page.touchscreen.tap(*point)
        else:
            page.mouse.click(*point)
        state(False)
        expect(menu).to_be_focused()
        expect(reveal).to_have_attribute("aria-pressed", "false")
        assert page.evaluate("window.previewClicks") == 0

        open_menu()
        activate(sidebar.locator("p").first)
        expect(sidebar.locator('a[aria-current="page"]')).to_be_focused()
        state(True)
        page.keyboard.press("Escape")
        state(False)
        expect(menu).to_be_focused()

        for width in (1360, 951):
            open_menu()
            page.set_viewport_size({"width": width, "height": 900})
            state(False, desktop=True)
            page.set_viewport_size(mobile)
            state(False)
        page.set_viewport_size({"width": 320, "height": 568})
        open_menu()
        assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
        assert sidebar.evaluate("nav => [...nav.querySelectorAll('a')].every(a => a.offsetHeight >= 44)")
        assert 320 - sidebar.bounding_box()["width"] >= 48
        dismiss.evaluate("el => el.click()")
        state(False)
        expect(menu).to_be_focused()
        page.set_viewport_size({"width": 568, "height": 320})
        activate(page.locator("#search"))
        finder = page.locator("#finder")
        expect(finder).to_be_visible()
        last = finder.locator("nav a").last
        last.scroll_into_view_if_needed()
        assert finder.locator("nav").evaluate("nav => nav.scrollTop > 0")
        for control in (last, finder.locator("input"), finder.locator("#close")):
            expect(control).to_be_in_viewport(ratio=0.99)
        # Select a point safely outside the left edge of the native dialog.
        box = finder.bounding_box()
        assert box and box["x"] > 10
        backdrop = (box["x"] / 2, box["y"] + box["height"] / 2)
        if touch:
            page.touchscreen.tap(*backdrop)
        else:
            page.mouse.click(*backdrop)
        expect(finder).to_be_hidden()
        activate(page.locator("#search"))
        expect(finder.locator("nav a").first).to_be_in_viewport(ratio=0.99)
        activate(finder.locator("#close"))
        state(False)

        page.set_viewport_size(mobile)
        page.goto(url + "index.html")
        open_menu("index.html")
        page.keyboard.press("Escape")
        state(False)
        expect(menu).to_be_focused()
        assert not errors, errors
    finally:
        page.close()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--site", type=Path, default=Path(__file__).resolve().parents[1] / "_site/ui")
    site = parser.parse_args().site
    with ThreadingHTTPServer(("127.0.0.1", 0), partial(Handler, directory=site)) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            browser = p.chromium.launch(executable_path=shutil.which("chromium"))
            for touch in (True, False):
                check(browser, f"http://127.0.0.1:{server.server_port}/", touch)
                print("UI Kit drawer passed with", "emulated touch" if touch else "mouse")
            browser.close()
        finally:
            server.shutdown()
