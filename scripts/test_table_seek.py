"""Exercise a real canvas, touch dispatch and agent metadata on both table views."""
import json
import shutil
import threading
from http.server import ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import expect, sync_playwright
from serve_static import make_handler


def exercise(browser, base, width, variant):
    page = browser.new_page(viewport={"width":width, "height":900}, has_touch=True)
    page.set_default_timeout(8000)
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    canvas = page.locator("#gpui-demo-canvas")
    cdp = page.context.new_cdp_session(page)

    def check(offset):
        page.wait_for_function("""px => JSON.parse(document.querySelector('canvas')
            .dataset.gpuiState || '{}').scroll === px""", arg=offset)
        state = json.loads(canvas.get_attribute("data-gpui-state"))
        assert state["rowCount"] == 100000 and state["firstRow"] == offset // 24
        assert state["endRow"] == min(100000, (offset + body + 23) // 24), state
        if scene == 3:
            assert json.loads(page.locator("#table-visible").get_attribute("data-gpui-state")) == state
        else:
            assert page.evaluate("window.__gpuiDocs.instance.describe().state") == state
            expect(page.locator("#ctrl-scroll")).to_have_value(str(offset))
        assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")

    for scene, path, body in ((3,"showcase/?variant="+variant+"#scene=table",436),
                              (111,"components/data-table/?variant="+variant,186)):
        page.goto(base + path)
        check(0)
        if scene == 3:
            row = page.locator("#table-row")
            row.fill("99999")
            page.locator("[data-gpui-id=table-jump]").tap()
            check(2400000 - body)
            for invalid in ["-1", "2.5", "100000"]:
                row.fill(invalid)
                row.press("Enter")
                check(2400000 - body)
            row.fill("43210")
            row.press("Enter")
            check(43210 * 24)
        for key, target in (("Home",0), ("ArrowDown",24), ("PageDown",24+body),
                            ("PageUp",24), ("ArrowUp",0), ("End",2400000-body), ("Home",0)):
            canvas.press(key)
            check(target)
        wheel = """(el,opts) => !el.dispatchEvent(new WheelEvent('wheel', {cancelable:true,...opts}))"""
        assert not canvas.evaluate(wheel, dict(deltaY=-10))
        assert not canvas.evaluate(wheel, dict(deltaY=100,ctrlKey=True))
        assert canvas.evaluate(wheel, dict(deltaY=1,deltaMode=1))
        check(24)
        assert canvas.evaluate(wheel, dict(deltaY=1,deltaMode=2))
        check(24+body)
        canvas.evaluate("el=>el.scrollIntoView({block:'center'})")
        rect = canvas.bounding_box()
        x, y = rect["x"] + rect["width"]/2, rect["y"] + rect["height"]*.8
        for kind, dy in (("touchStart",0),("touchMove",28),("touchMove",54),("touchEnd",0)):
            cdp.send("Input.dispatchTouchEvent", dict(type=kind, touchPoints=[] if kind=="touchEnd"
                     else [dict(x=x,y=y-dy)]))
        page.wait_for_function("""min => JSON.parse(document.querySelector('canvas')
            .dataset.gpuiState).scroll > min""", arg=24+body)
        actual = page.evaluate("window.__gpuiDocs.instance.getPropF32(23)")
        check(actual)
        if scene == 3:
            page.locator("#scene-editor").click()
            expect(page.locator("#table-nav")).to_be_hidden()
            expect(canvas).to_have_attribute("data-gpui-scene", "2")
            page.locator("#scene-table").click()
            check(actual)
        else:
            page.locator("#btn-share-demo").click()
            page.reload()
            check(actual)
            page.locator("#btn-reset-demo").click()
            check(0)
    assert not errors, errors
    page.close()
    print(width, variant, "table OK", flush=True)


if __name__ == "__main__":
    class Handler(make_handler(str(Path(__file__).resolve().parents[1] / "_site"), "/gpui-c/")):
        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        for width, variant in ((320,"scalar"), (390,"auto"), (1360,"auto")):
            exercise(browser, f"http://127.0.0.1:{server.server_port}/gpui-c/", width, variant)
        browser.close()
        server.shutdown()
