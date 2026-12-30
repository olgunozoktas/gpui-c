"""Compare platform viewer fit, panning and keyboard focus on built sites."""
import argparse
import json
import shutil
import threading
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import sync_playwright

from bench_native_previews import Handler
from native_catalog_check import HOSTS


SIZES = [(568, 320), (667, 375), (844, 390), (915, 412), (320, 568), (390, 844),
         (1360, 900), (390, 844), (844, 390), (390, 844)]
MEASURE = """async dialog => {
    await new Promise(done => requestAnimationFrame(() => requestAnimationFrame(done)));
    const frame = dialog.querySelector('.viewer-frame');
    const bar = dialog.querySelector('.viewer-bar:last-child').getBoundingClientRect();
    const size = dialog.querySelector('[data-viewer-size]');
    const actual = size.getAttribute('aria-pressed') === 'true';
    const dx = frame.scrollWidth - frame.clientWidth;
    const dy = frame.scrollHeight - frame.clientHeight;
    return {
        overflow: dialog.scrollHeight - dialog.clientHeight,
        bar_visible: bar.bottom <= innerHeight && bar.top >= 0,
        focused: dialog.contains(document.activeElement),
        size_visible: !!size.offsetWidth,
        usable: actual ? Math.abs(dx / 2 - frame.scrollLeft) <= 1 &&
            Math.abs(dy / 2 - frame.scrollTop) <= 1 : dx === 0 && dy === 0
    };
}"""


def trial(browser, url, verify):
    page = browser.new_page(has_touch=True, reduced_motion="reduce")
    page.goto(url + "platforms/android/#components")
    page.locator('[data-native-zoom="button"]').click()
    dialog = page.locator("#native-viewer")
    size = dialog.locator("[data-viewer-size]")
    frame = dialog.locator(".viewer-frame")
    dialog.locator("img").evaluate("el => el.decode()")
    rows = []
    for i, (w, h) in enumerate(SIZES):
        page.set_viewport_size(dict(width=w, height=h))
        if i == 5:
            size.focus()
            page.keyboard.press("Enter")
        row = dialog.evaluate(MEASURE)
        rows.append(dict(width=w, height=h, **row))
        if verify:
            assert not row["overflow"] and all(row[k] for k in
                ("bar_visible", "focused", "size_visible", "usable")), rows[-1]
            if i >= 5:
                assert size.get_attribute("aria-pressed") == "true"
                assert size.evaluate("el => el === document.activeElement")
            if i == 6:
                page.keyboard.press("ArrowRight")
                assert dialog.get_attribute("data-native-current") == "checkbox"
                page.keyboard.press("ArrowLeft")
    if verify:
        frame.focus()
        page.keyboard.press("ArrowRight")
        assert frame.evaluate("el => el.scrollLeft > (el.scrollWidth - el.clientWidth) / 2 + 1")
        assert dialog.get_attribute("data-native-current") == "button"
        dialog.locator("[data-viewer-next]").click()
        assert dialog.evaluate(MEASURE)["usable"]
        page.set_viewport_size(dict(width=568, height=320))
        assert dialog.evaluate(MEASURE)["usable"]
        frame.focus()
        page.keyboard.press("ArrowDown")
        assert frame.evaluate("el => el.scrollTop > (el.scrollHeight - el.clientHeight) / 2 + 1")
        assert dialog.get_attribute("data-native-current") == "checkbox"
        size.focus()
        page.keyboard.press("Enter")
        assert size.get_attribute("aria-pressed") == "false"
        assert dialog.evaluate(MEASURE)["usable"]
        page.set_viewport_size(dict(width=1360, height=900))
        assert dialog.evaluate(MEASURE)["focused"]
        assert size.evaluate("el => el === document.activeElement && !!el.offsetWidth")
        frame.focus()
        assert not size.is_visible()
    kept_focus = dialog.evaluate("""async viewer => {
        const closed = new Promise(resolve => viewer.addEventListener('close', resolve, {once:true}));
        viewer.close();
        const search = document.querySelector('#native-filter');
        search.focus();
        await closed;
        return document.activeElement === search;
    }""")
    page.close()
    if verify:
        assert kept_focus
    return dict(sizes=rows, kept_focus=kept_focus)


def check_landscape(browser, url):
    page = browser.new_page(viewport={"width": 568, "height": 320}, has_touch=True, reduced_motion="reduce")
    checked = {}
    for host in sorted(HOSTS):
        page.goto(url + f"platforms/{host}/#components")
        # The initial #components smooth scroll can still be moving under a tap.
        trigger = page.locator('[data-native-zoom="button"]')
        page.locator("#native-filter").wait_for()
        trigger.evaluate("""async button => {
            await document.fonts.ready;
            button.scrollIntoView({block:"center", behavior:"instant"});
            await button.previousElementSibling.querySelector("img").decode();
            button.scrollIntoView({block:"center", behavior:"instant"});
            await new Promise(done => requestAnimationFrame(() => requestAnimationFrame(done)));
            const r = button.getBoundingClientRect();
            if (document.elementFromPoint(r.x + r.width/2, r.y + r.height/2) !== button)
                throw Error("Expand control obscured on " + location.pathname);
        }""")
        trigger.tap()
        page.wait_for_function("""() => document.querySelector('#native-viewer')?.open ||
                                 !location.pathname.includes('/platforms/')""", timeout=5000)
        assert page.url == url + f"platforms/{host}/#components", (host, page.url)
        checked[host] = page.locator("#native-viewer").evaluate("""async viewer => {
            const frame = viewer.querySelector('.viewer-frame');
            const links = document.querySelectorAll('#components [data-native-zoom]');
            const found = new Set();
            for (const link of links) {
                const img = viewer.querySelector('img');
                await img.decode();
                const id = viewer.dataset.nativeCurrent;
                if (found.has(id) || id !== link.dataset.nativeZoom ||
                    viewer.scrollHeight > viewer.clientHeight || viewer.scrollWidth > viewer.clientWidth ||
                    frame.scrollHeight > frame.clientHeight || frame.scrollWidth > frame.clientWidth ||
                    !img.clientHeight || !img.clientWidth || !viewer.contains(document.activeElement))
                    throw Error("Landscape preview mismatch " + id);
                found.add(id);
                viewer.querySelector('[data-viewer-next]').click();
            }
            return found.size;
        }""")
        assert checked[host] > 0
        page.locator("[data-viewer-close]").tap()
    page.close()
    return checked


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("site", type=Path)
    parser.add_argument("--baseline", type=Path)
    args = parser.parse_args()
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        result = dict(chromium=browser.version)
        for name, path in [("baseline", args.baseline), ("candidate", args.site)]:
            if path is None:
                continue
            with ThreadingHTTPServer(("127.0.0.1", 0), partial(Handler, directory=path)) as server:
                thread = threading.Thread(target=server.serve_forever, daemon=True)
                thread.start()
                try:
                    url = f"http://127.0.0.1:{server.server_port}/"
                    result[name] = trial(browser, url, name == "candidate")
                    if name == "candidate":
                        result["landscape_568x320"] = check_landscape(browser, url)
                finally:
                    server.shutdown()
                    thread.join()
        browser.close()
        print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
