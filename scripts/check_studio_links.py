"""Verify nested gallery anchors after native fragment scrolling and repeated visits."""
import argparse
import shutil
import threading
from functools import partial
from http.server import ThreadingHTTPServer

from playwright.sync_api import expect, sync_playwright

from test_ui_kit import ROOT, Handler


def check(page, name):
    shell = page.locator("#example-app-shell")
    expect(shell.locator("#example-" + name)).to_be_visible()
    bounds = shell.evaluate("""async el => {
        await new Promise(done => requestAnimationFrame(() => requestAnimationFrame(done)));
        const top = document.querySelector(".topbar").getBoundingClientRect().bottom;
        const title = el.querySelector(".gk-app-heading").getBoundingClientRect();
        const start = el.getBoundingClientRect().top;
        return [top, start, title.bottom, innerHeight];
    }""")
    top, start, title, height = bounds
    assert top <= start < title <= height, (page.viewport_size, name, bounds)
    return start


def run(browser, url, width, motion):
    page = browser.new_page(viewport={"width":width, "height":950}, reduced_motion=motion)
    page.set_default_timeout(8000)
    try:
        positions = []
        for name in ("tasks", "projects", "invitations", "settings"):
            # Change the query to exercise fresh document loads on every link.
            page.goto(url + "?pane=" + name + "#example-" + name)
            positions.append(round(check(page, name), 1))
            if name == "tasks":
                menu = page.locator('#example-app-shell [data-gpui-part="toggle"]')
                if menu.is_visible():
                    menu.click()
                page.locator('#example-app-shell').get_by_role('button', name='Overview', exact=True).click()
                page.locator('.kit-jumps [href="#example-tasks"]').click()
                check(page, name)
        print(width, motion, positions, flush=True)
    finally:
        page.close()


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--site", default=str(ROOT / "_site"))
    args = parser.parse_args()
    handler = partial(Handler, directory=args.site)
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            for motion in ("reduce", "no-preference"):
                for width in (390, 320, 1360):
                    run(browser, f"http://127.0.0.1:{server.server_port}/ui-kit/", width, motion)
            browser.close()
        finally:
            server.shutdown()
