"""Exercise trusted Chromium touch gestures on the built gallery range slider."""
import argparse
from http.server import ThreadingHTTPServer
from pathlib import Path
import shutil
import threading

from playwright.sync_api import expect, sync_playwright

from serve_static import make_handler


def check(browser, url):
    page = browser.new_page(viewport={"width": 390, "height": 900}, is_mobile=True, has_touch=True,
                            reduced_motion="reduce")
    page.set_default_timeout(7000)
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    cdp = page.context.new_cdp_session(page)
    slider = page.locator('[data-gpui-scope="range-slider"]')
    low = slider.get_by_role("slider", name="Minimum")
    high = slider.get_by_role("slider", name="Maximum")
    rail = slider.locator('[data-gpui-part="track"]')

    def point(percent):
        rail.evaluate("el => el.scrollIntoView({block:'center', behavior:'instant'})")
        box = rail.bounding_box()
        x, y = box["x"] + box["width"] * percent / 100, box["y"] + box["height"] / 2
        assert rail.evaluate("(el, [x,y]) => el.contains(document.elementFromPoint(x,y))", [x, y]), box
        return x, y, box["width"]

    def touch(kind, x=None, y=None):
        points = [] if x is None else [{"id": 1, "x": x, "y": y, "radiusX": 1, "radiusY": 1}]
        cdp.send("Input.dispatchTouchEvent", {"type": kind, "touchPoints": points})

    def values(lower, upper):
        actual = slider.evaluate("""root => {
            const [low, high] = root.querySelectorAll("input");
            const state = el => JSON.parse(el.dataset.gpuiState);
            const {lower,upper} = state(root);
            if (lower !== low.valueAsNumber || upper !== high.valueAsNumber ||
                lower !== state(low).value || upper !== state(high).value ||
                low.getAttribute("aria-valuemax") !== String(upper) ||
                high.getAttribute("aria-valuemin") !== String(lower))
                throw Error("Range state differs from control values or accessible limits");
            return [lower, upper];
        }""")
        assert actual == [lower, upper], (actual, [lower, upper])

    def drag(start, end, cancel=False):
        x, y, width = point(start)
        touch("touchStart", x, y)
        for step in range(1, 6):
            touch("touchMove", x + (end - start) * width * step / 500, y)
        touch("touchCancel" if cancel else "touchEnd")
        assert page.evaluate("touches.at(-1)") == ("pointercancel" if cancel else "pointerup")

    try:
        page.goto(url + "ui-kit/#example-range-slider")
        expect(rail).to_be_visible()
        rail.evaluate("""el => {
            window.touches = [];
            for (const type of ["pointerdown", "pointerup", "pointercancel"]) {
                document.addEventListener(type, event => {
                    if (event.isTrusted && event.pointerType === "touch") touches.push(type);
                }, true);
            }
        }""")
        values(25, 75)
        low.press("End")
        values(75, 75)
        drag(75, 30)
        values(30, 75)
        expect(low).to_be_focused()
        high.press("Home")
        values(30, 30)
        drag(30, 85)
        values(30, 85)
        expect(high).to_be_focused()

        x, y, _ = point(40)
        touch("touchStart", x, y)
        touch("touchEnd")
        values(40, 85)
        expect(low).to_be_focused()
        drag(85, 70, cancel=True)
        values(40, 70)
        drag(40, 25)
        values(25, 70)
        expect(low).to_be_focused()

        # A keyboard edit must release the current touch so the next move
        # and pointerup cannot overwrite it. Mirror the rail for RTL as well.
        x, y, width = point(25)
        touch("touchStart", x, y)
        touch("touchMove", x + width * .1, y)
        values(35, 70)
        low.press("Home")
        touch("touchMove", x + width * .2, y)
        touch("touchEnd")
        values(0, 70)
        slider.evaluate("el => el.dir = 'rtl'")
        low.press("End")
        values(70, 70)
        drag(30, 75)
        values(25, 70)
        slider.evaluate("el => el.removeAttribute('dir')")

        # Start between thumbs so even a pointerdown-only change is observable.
        x, y, _ = point(40)
        before = slider.evaluate("""root => {
            window.rangeWrites = 0;
            new MutationObserver(entries => { rangeWrites += entries.length; })
                .observe(root, {attributes:true, attributeFilter:["data-gpui-state"]});
            return scrollY;
        }""")
        touch("touchStart", x, y)
        for step in range(1, 10):
            touch("touchMove", x + 4, y - 12 * step)
        touch("touchEnd")
        page.wait_for_function("start => scrollY > start + 24", arg=before)
        assert page.evaluate("touches.at(-1)") == "pointercancel"
        values(25, 70)
        assert page.evaluate("rangeWrites") == 0, "Vertical pan republished the range"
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
            check(browser, f"http://127.0.0.1:{server.server_port}/gpui-c/")
            browser.close()
        finally:
            server.shutdown()
    print("Gallery range touch drag, tap, cancellation and scrolling passed")
