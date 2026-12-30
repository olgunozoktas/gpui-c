"""Exercise native catalog touch targets with default motion and a late docs module."""
import argparse
from functools import partial
from hashlib import sha256
from http.server import ThreadingHTTPServer
import json
from pathlib import Path
import shutil
import threading
from urllib.parse import urlsplit

from playwright.sync_api import sync_playwright

from native_catalog_check import HOSTS
from test_platform_guides import Handler


TRACE = """() => {
    for (const type of ["pointerdown", "click"]) {
        document.addEventListener(type, e => {
            const b = document.querySelector('[data-native-zoom="button"]');
            if (!b) return;
            if (type === "click") window.tapFinished = true;
            console.log("touch-trace " + JSON.stringify({
                type, pointer:e.pointerType, clientY:Math.round(e.clientY),
                target:e.target.closest("[data-gpui-id]")?.dataset.gpuiId || e.target.localName,
                buttonY:Math.round(b.getBoundingClientRect().top), scrollY:Math.round(scrollY)
            }));
        }, true);
    }
}"""
POSITION = """button => {
    const r = button.getBoundingClientRect();
    return {x:Math.round(r.x+r.width/2), y:Math.round(r.y+r.height/2),
            documentY:Math.round(r.y + scrollY), scrollY:Math.round(scrollY),
            filterHeight:document.querySelector("#native-filter").offsetHeight};
}"""


def visit(browser, origin, host, gate, delayed):
    with browser.new_page(viewport={"width": 568, "height": 320}, has_touch=True,
                          reduced_motion="no-preference") as page:
        events = []
        page.on("console", lambda msg: events.append(json.loads(msg.text[12:]))
                if msg.text.startswith("touch-trace ") else None)
        page.add_init_script(f"({TRACE})()")
        url = origin + f"/platforms/{host}/#components"
        zoom = page.locator('[data-native-zoom="button"]')
        row = {"events": events}
        if delayed:
            gate.clear()
            try:
                page.goto(url, wait_until="commit")
                zoom.wait_for(timeout=8000)
                zoom.evaluate("""async button => {
                    await document.fonts.ready;
                    button.scrollIntoView({block:"center",behavior:"instant"});
                    await button.previousElementSibling.querySelector("img").decode();
                    await new Promise(done => requestAnimationFrame(() => requestAnimationFrame(done)));
                }""")
                row["before"] = zoom.evaluate(POSITION)
                if gate.is_set():
                    raise AssertionError("Module gate released too early")
            finally:
                gate.set()
            page.wait_for_load_state("load")
            page.locator("#native-filter").wait_for()
            row["after"] = zoom.evaluate(POSITION)
            # A real tap at the same screen point, without locator auto-scrolling.
            page.touchscreen.tap(row["before"]["x"], row["before"]["y"])
        else:
            page.goto(url)
            zoom.tap(timeout=8000)
        page.wait_for_function("""() => document.querySelector('#native-viewer')?.open ||
            !location.pathname.includes('/platforms/') || window.tapFinished""", timeout=5000)
        row["viewer"] = page.url == url and page.locator("#native-viewer").get_attribute(
            "data-native-current") == "button"
        return row


def run(browser, site, check):
    gate = threading.Event()
    gate.set()

    class Delayed(Handler):
        def do_GET(self):
            if urlsplit(self.path).path == "/assets/docs-app.js" and not gate.wait(15):
                gate.set()
                return self.send_error(504)
            super().do_GET()

    with ThreadingHTTPServer(("127.0.0.1", 0), partial(Delayed, directory=site)) as server:
        origin = f"http://127.0.0.1:{server.server_port}"
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        rows = {}
        try:
            for host in sorted(HOSTS):
                rows[host] = {}
                for mode in ("direct", "delayed"):
                    row = visit(browser, origin, host, gate, mode == "delayed")
                    rows[host][mode] = row
                    if check:
                        assert row["viewer"], (host, mode, row)
                        assert [(e["type"], e["target"]) for e in row["events"]] == [
                            (kind, f"native-{host}-zoom-button") for kind in ("pointerdown", "click")
                        ], (host, mode, row)
                        if mode == "delayed":
                            assert row["before"]["filterHeight"] > 0
                            assert row["before"] == row["after"], (host, row)
        finally:
            gate.set()
            server.shutdown()
            thread.join()
    hashes = {path: sha256((site / path).read_bytes()).hexdigest()
              for path in ("platforms/catalog.css", "platforms/previews.js", "assets/docs-app.js")}
    return dict(sha256=hashes, guides=rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("site", type=Path)
    parser.add_argument("--baseline", type=Path)
    args = parser.parse_args()
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        result = dict(chromium=browser.version, viewport=[568, 320])
        if args.baseline:
            result["baseline"] = run(browser, args.baseline, False)
        result["candidate"] = run(browser, args.site, True)
        browser.close()
        print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
