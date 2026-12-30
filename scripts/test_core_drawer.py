"""Exercise the core documentation drawer above a real WASM demo checkbox."""
import argparse
from http.server import ThreadingHTTPServer
from pathlib import Path
import shutil
import threading

from playwright.sync_api import expect, sync_playwright

from serve_static import make_handler


def check(browser, url, touch):
    mobile = {"width": 390, "height": 900}
    page = browser.new_page(viewport=mobile, is_mobile=touch, has_touch=touch, reduced_motion="reduce")
    page.set_default_timeout(8000)
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    menu = page.locator("#menu-toggle")
    sidebar = page.locator("#sidebar")
    dismiss = page.locator("#menu-dismiss")
    checkbox = page.locator("#ctrl-disabled")

    def state(opened, desktop=False):
        expect(menu).to_have_attribute("aria-expanded", str(opened).lower())
        expect(menu).to_have_attribute("data-gpui-id", "docs-menu")
        expect(menu).to_have_attribute("data-gpui-action", "activate")
        page.wait_for_function("""expanded => {
            const button = document.getElementById("menu-toggle");
            const state = JSON.parse(button.dataset.gpuiState || "{}");
            return state.expanded === expanded && state.disabled === false;
        }""", arg=opened)
        expect(menu).to_be_visible(visible=not desktop)
        expect(sidebar).to_be_visible(visible=opened or desktop)
        expect(dismiss).to_be_visible(visible=opened)

    def open_menu():
        if touch:
            menu.tap()
        else:
            menu.click()
        state(True)
        current = sidebar.locator('a[aria-current="page"]')
        expect(current).to_be_focused()
        expect(current).to_be_in_viewport()
        expect(dismiss).to_have_attribute("data-gpui-id", "docs-menu-dismiss")
        expect(dismiss).to_have_attribute("data-gpui-action", "dismiss")
        assert dismiss.evaluate("""el =>
            JSON.parse(el.dataset.gpuiActions).includes(el.dataset.gpuiAction) &&
            JSON.parse(el.dataset.gpuiState).disabled === false""")

    try:
        page.goto(url + "components/button/")
        page.wait_for_function("() => !!window.__gpuiDocs?.instance")
        expect(checkbox).not_to_be_checked()
        state(False)
        assert menu.evaluate("""el => JSON.parse(el.dataset.gpuiActions).includes("activate")""")

        # A coordinate tap tests hit detection. Locator clicks would wait for the overlay to disappear.
        point = checkbox.evaluate("""el => {
            el.scrollIntoView({block:"center", behavior:"instant"});
            const box = el.getBoundingClientRect();
            const x = box.left + box.width / 2, y = box.top + box.height / 2;
            if (document.elementFromPoint(x, y) !== el) throw Error("Checkbox not reachable");
            window.checkboxClicks = 0;
            el.addEventListener("click", () => ++window.checkboxClicks);
            return [x, y];
        }""")
        assert point[0] > 320, "Demo checkbox must be beside the drawer"
        open_menu()
        assert dismiss.evaluate("(el, [x,y]) => el.contains(document.elementFromPoint(x,y))", point)
        if touch:
            page.touchscreen.tap(*point)
        else:
            page.mouse.click(*point)
        state(False)
        expect(menu).to_be_focused()
        expect(checkbox).not_to_be_checked()
        assert page.evaluate("window.checkboxClicks") == 0

        open_menu()
        page.keyboard.press("Escape")
        state(False)
        expect(menu).to_be_focused()

        open_menu()
        page.set_viewport_size({"width": 901, "height": 900})
        state(False, desktop=True)
        page.set_viewport_size(mobile)
        state(False)
        for width, height, zoom in [(320, 568, 200), (568, 320, 200), (560, 320, 125)]:
            page.evaluate("z => document.documentElement.style.fontSize = z + '%'", zoom)
            page.set_viewport_size({"width": width, "height": height})
            open_menu()
            page.wait_for_function("""() => {
                const header = document.querySelector(".topbar").getBoundingClientRect();
                const drawer = document.querySelector(".sidebar").getBoundingClientRect();
                return Math.abs(header.bottom - drawer.top) < 1;
            }""")
            expect(sidebar.locator('a[aria-current="page"]')).to_be_in_viewport(ratio=0.99)
            page.keyboard.press("Escape")
            state(False)
            search = page.locator("#site-search")
            search.fill("gpui")
            results = page.locator("#search-results")
            expect(results.locator("a").first).to_be_visible()
            assert results.evaluate("""el => {
                const box = el.getBoundingClientRect();
                return box.left >= 0 && box.top >= 0 && box.right <= innerWidth &&
                    box.bottom <= innerHeight && box.height > 0;
            }"""), (width, height, results.bounding_box())
            search.press("Escape")
            expect(results).to_be_hidden()
        assert not errors, errors
    finally:
        page.close()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--site-dir", type=Path, default=Path(__file__).resolve().parents[1] / "_site")
    site = parser.parse_args().site_dir

    class Handler(make_handler(str(site), "/gpui-c/")):
        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            browser = p.chromium.launch(executable_path=shutil.which("chromium"))
            for touch in (True, False):
                check(browser, f"http://127.0.0.1:{server.server_port}/gpui-c/", touch)
                print("Core drawer passed with", "emulated touch" if touch else "mouse")
            browser.close()
        finally:
            server.shutdown()
