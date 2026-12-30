"""Exercise trusted touch input on the generated split layout reference page."""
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


def check(browser, url):
    page = browser.new_page(viewport={"width": 820, "height": 760}, is_mobile=True, has_touch=True,
                            reduced_motion="reduce")
    page.set_default_timeout(5000)
    cdp = page.context.new_cdp_session(page)
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    divider = page.locator("#preview").get_by_role("separator")

    def point(offset=0):
        divider.evaluate("el => el.scrollIntoView({block:'center', behavior:'instant'})")
        box = divider.bounding_box()
        x, y = box["x"] + box["width"] / 2 + offset, box["y"] + box["height"] / 2
        assert divider.evaluate("(el, [x,y]) => document.elementFromPoint(x,y) === el", [x, y])
        return x, y

    def touch(kind, x=None, y=None):
        points = [] if x is None else [{"id": 1, "x": x, "y": y, "radiusX": 1, "radiusY": 1}]
        cdp.send("Input.dispatchTouchEvent", {"type": kind, "touchPoints": points})

    def ratio(value):
        expect(divider).to_have_attribute("aria-valuenow", str(value))
        expect(divider).to_have_attribute("aria-valuetext", f"{value}%")
        assert divider.evaluate("""(el, value) => {
            const root = el.closest(".gk-split");
            const aside = document.getElementById(el.getAttribute("aria-controls"));
            return root.contains(aside) && JSON.parse(root.dataset.gpuiState).ratio === value &&
                JSON.parse(el.dataset.gpuiState).valuenow === String(value) &&
                Math.abs(aside.getBoundingClientRect().width * 100 / root.clientWidth - value) < 0.2;
        }""", value), "ARIA, geometry and agent state disagree"

    try:
        page.goto(url)
        expect(divider).to_have_accessible_name("Design review")
        for key, value in (("orientation", "vertical"), ("valuemin", "30"), ("valuemax", "60")):
            expect(divider).to_have_attribute("aria-" + key, value)
        expect(divider).to_have_attribute("data-gpui-action", "resize")
        ratio(44)
        width = divider.evaluate("""el => {
            window.touches = [];
            for (const type of ["pointerdown", "pointerup", "pointercancel"]) {
                el.addEventListener(type, e => {
                    if (e.isTrusted && e.pointerType === "touch") touches.push(e.type);
                });
            }
            return el.closest(".gk-split").clientWidth;
        }""")
        assert divider.bounding_box()["width"] >= 44, "Narrow touch target"
        x, y = point(21)
        touch("touchStart", x, y)
        for step in range(1, 6):
            touch("touchMove", x + width * step / 50, y)
        touch("touchEnd")
        ratio(54)
        expect(divider).to_be_focused()
        assert page.evaluate("touches.join()") == "pointerdown,pointerup"

        # Cancel after capture and begin a new gesture at the divider's current position.
        x, y = point()
        touch("touchStart", x, y)
        touch("touchMove", x - width * .06, y)
        ratio(48)
        touch("touchCancel")
        ratio(48)
        assert page.evaluate("touches.at(-1)") == "pointercancel"
        x, y = point(-21)
        touch("touchStart", x, y)
        touch("touchMove", x - width * .08, y)
        touch("touchEnd")
        ratio(40)

        # A small sideways wobble before the browser takes over a vertical pan
        # can round to one percentage point on a tablet-sized container.
        x, y = point()
        divider.evaluate("""el => {
            window.ratioWrites = 0;
            new MutationObserver(entries => { ratioWrites += entries.length; })
                .observe(el, {attributes:true, attributeFilter:["aria-valuenow"]});
        }""")
        touch("touchStart", x, y)
        touch("touchMove", x + 5, y)
        touch("touchEnd")
        ratio(40)
        assert page.evaluate("touches.at(-1)") == "pointerup"
        assert page.evaluate("ratioWrites") == 0, "Jitter-only touch resized the split"

        before = page.evaluate("scrollY")
        touch("touchStart", x, y)
        for step in range(1, 10):
            touch("touchMove", x + 4, y - step * 12)
        touch("touchEnd")
        page.wait_for_function("start => scrollY > start + 24", arg=before)
        assert page.evaluate("touches.at(-1)") == "pointercancel"
        ratio(40)
        assert page.evaluate("ratioWrites") == 0, "Vertical pan transiently resized the split"

        page.emulate_media(forced_colors="active")
        divider.press("ArrowRight")
        ratio(41)
        assert divider.evaluate("""el => {
            const grip = getComputedStyle(el, "::before");
            const line = getComputedStyle(el, "::after");
            return matchMedia("(forced-colors: active)").matches && el.matches(":focus-visible") &&
                grip.content !== "none" && parseFloat(grip.borderTopWidth) > 0 &&
                grip.borderTopColor !== grip.backgroundColor &&
                line.content !== "none" && parseFloat(line.borderInlineStartWidth) >= 2 &&
                line.borderInlineStartColor !== grip.backgroundColor &&
                [grip, getComputedStyle(el)].some(s => s.outlineStyle !== "none" &&
                    parseFloat(s.outlineWidth) >= 2 && s.outlineColor !== grip.backgroundColor);
        }"""), "Missing visible divider or keyboard focus in forced colors"
        # Both contacts start on the divider. The browser must own pinch zoom.
        x, y = point()
        start_scale = page.evaluate("visualViewport.scale")
        for radius in range(30, 141, 10):
            cdp.send("Input.dispatchTouchEvent", {
                "type": "touchStart" if radius == 30 else "touchMove",
                "touchPoints": [{"x": x, "y": y + sign * radius, "id": index}
                                for index, sign in enumerate((-1, 1), 1)]})
        touch("touchEnd")
        page.wait_for_function("initial => visualViewport.scale > initial * 1.1", arg=start_scale)
        ratio(41)
        assert not errors, errors
    finally:
        page.close()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--site", type=Path, default=Path(__file__).resolve().parents[1] / "_site/ui")
    handler = partial(Handler, directory=str(parser.parse_args().site))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            browser = p.chromium.launch(executable_path=shutil.which("chromium"))
            check(browser, f"http://127.0.0.1:{server.server_port}/split-layout.html")
            browser.close()
        finally:
            server.shutdown()
    print("Split divider touch, cancellation, vertical scrolling, pinch zoom and forced colors passed")
