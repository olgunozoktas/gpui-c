"""Measure Linux guide HTTP body bytes in Chromium, with routing disabling HTTP cache.

Pass one or more built site roots. Each persisted theme starts in a fresh context.
Measure the initial viewport, force all lazy previews to decode, then toggle once.
Resource Timing decodedBodySize excludes headers and measures PNG files before
pixel expansion. Only completed, nonempty downloads contribute to byte counts.
"""
import argparse
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import shutil
import threading

from playwright.sync_api import expect, sync_playwright


VIEWPORT = {"width": 1280, "height": 800}
PREVIEWS = "/platforms/previews/"


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def wrong_theme(path, theme):
    return path.startswith(PREVIEWS + "light/") != (theme == "light")


def measure(page, theme, switched=False):
    page.wait_for_load_state("networkidle")
    entries = page.evaluate("""types => types.flatMap(type =>
        performance.getEntriesByType(type).filter(e => e.decodedBodySize > 0)
          .map(e => [new URL(e.name).pathname, e.decodedBodySize]))""",
                            ["resource"] if switched else ["navigation", "resource"])
    previews = [(p, n) for p, n in entries if p.startswith(PREVIEWS)]
    wrong = [n for p, n in previews if wrong_theme(p, theme)]
    return dict(requests=len(entries), decoded_bytes=sum(n for _, n in entries),
                previews=len(previews), preview_bytes=sum(n for _, n in previews),
                wrong_downloads=len(wrong), wrong_bytes=sum(wrong))


def gallery(page, theme):
    expect(page.locator("html")).to_have_attribute("data-theme", theme)
    images = page.locator("#components a[data-native-id] img")
    paths = images.evaluate_all("""images => Promise.all(images.map(async image => {
        image.loading = 'eager';
        await image.decode();
        return new URL(image.currentSrc).pathname;
    }))""")
    if not paths or any(not path.startswith(PREVIEWS) for path in paths):
        raise ValueError(f"Unexpected preview sources: {paths}")
    return dict(images=len(paths), wrong_displayed=sum(wrong_theme(p, theme) for p in paths))


def session(browser, origin, start, target):
    with browser.new_context(viewport=VIEWPORT, service_workers="block", storage_state={
        "cookies": [], "origins": [{"origin": origin, "localStorage": [
            {"name": "gk-docs-theme", "value": start}]}]
    }) as context:
        context.route("**/*", lambda route: route.continue_()
                      if route.request.url.startswith(origin + "/") else route.abort())
        page = context.new_page()
        page.goto(origin + "/platforms/linux/", wait_until="networkidle")
        initial = measure(page, start)
        displayed = gallery(page, start)
        full = measure(page, start) | displayed
        page.evaluate("performance.clearResourceTimings()")
        page.locator("#theme-toggle").click()
        displayed = gallery(page, target)
        switched = measure(page, target, switched=True) | displayed
        return dict(initial=initial, full=full, switch_to=target, switched=switched)


def benchmark(browser, root):
    if not (root / "platforms/linux/index.html").is_file():
        raise FileNotFoundError(root / "platforms/linux/index.html")
    with ThreadingHTTPServer(("127.0.0.1", 0), partial(Handler, directory=root)) as server:
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            origin = f"http://127.0.0.1:{server.server_port}"
            return {start: session(browser, origin, start, target)
                    for start, target in (("light", "dark"), ("dark", "light"))}
        finally:
            server.shutdown()
            thread.join()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sites", type=Path, nargs="+")
    args = parser.parse_args()
    with sync_playwright() as playwright:
        browser = playwright.chromium.launch(executable_path=shutil.which("chromium"))
        sites = {str(root): benchmark(browser, root) for root in args.sites}
        print(json.dumps(dict(chromium=browser.version, viewport=VIEWPORT, sites=sites)))
        browser.close()


if __name__ == "__main__":
    main()
