"""Compare keyboard visibility and history on a generated field reference."""
import argparse
import json
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path
import shutil
import threading

from playwright.sync_api import expect, sync_playwright

from test_platform_guides import Handler, SITE

VISIBLE = """el => {
    const r = el.getBoundingClientRect();
    const header = document.querySelector('.topbar').getBoundingClientRect().bottom;
    return document.activeElement === el && r.top >= header && r.bottom <= innerHeight &&
        el.contains(document.elementFromPoint(r.x+r.width/2,r.y+r.height/2));
}"""


def run(page, url):
    page.goto(url + "#field-ios")
    page.wait_for_selector("#tab-ios[data-gpui-state]")
    page.evaluate("""async () => {
      await document.fonts.ready;
      const end = document.querySelector('#tab-ios');
      end.focus({preventScroll:true});
      const start = document.querySelector('#tab-linux').getBoundingClientRect().top;
      scrollBy({top:start-10,behavior:"instant"});
    }""")
    page.keyboard.press("Home")
    linux = page.locator("#tab-linux")
    expect(linux).to_be_focused()
    expect(page.locator("#tab-ios")).to_have_attribute("aria-selected", "true")
    result = {"home_visible": linux.evaluate(VISIBLE)}
    page.keyboard.press("ArrowLeft")
    expect(page.locator("#tab-ios")).to_be_focused()
    page.keyboard.press("Home")
    page.keyboard.press("ArrowRight")
    page.keyboard.press("Enter")
    page.wait_for_url("**/#field-windows")
    page.go_back()
    expect(page.locator("#tab-ios")).to_have_attribute("aria-selected", "true")
    result["back_focus"] = page.evaluate("document.activeElement.id === 'tab-ios'")
    page.go_forward()
    expect(page.locator("#tab-windows")).to_have_attribute("aria-selected", "true")
    page.locator('[href="#field-api"]').click()
    page.wait_for_url("**/#field-api")
    page.locator("#tab-ios").click()
    page.go_back()
    page.wait_for_url("**/#field-api")
    page.wait_for_function("() => document.readyState === 'complete'")
    result["section_back"] = page.locator("#field-views").get_attribute("data-gpui-platform")
    page.reload()
    page.wait_for_selector("#tab-windows[data-gpui-state]")
    result["section_reload"] = page.locator("#field-views").get_attribute("data-gpui-platform")
    return result


def check_fresh_entry(browser, origin):
    with browser.new_page(forced_colors="active", viewport={"width": 320, "height": 480}) as page:
        page.goto(origin + "#field-api")
        tab = page.locator("#tab-linux")
        expect(tab).to_have_attribute("aria-selected", "true")
        expect(tab).to_have_css("text-decoration-line", "underline")
        page.evaluate('history.replaceState({gpuiFieldTab:"#missing", other:42}, "")')
        page.reload()
        expect(tab).to_have_attribute("aria-selected", "true")
        assert page.evaluate("history.state") == {"gpuiFieldTab": "#field-linux", "other": 42}
        tab.focus()
        page.keyboard.press("ArrowLeft")
        expect(page.locator("#tab-ios")).to_be_focused()
        page.keyboard.press("Tab")
        expect(page.locator(".field-tabs [tabindex='0']")).to_have_id("tab-linux")


def measure(browser, site, *, baseline=False):
    rows = {}
    with ThreadingHTTPServer(("127.0.0.1", 0), partial(Handler, directory=str(site))) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        if not baseline:
            check_fresh_entry(browser, f"http://127.0.0.1:{server.server_port}/components/field/")
        for width, height in [(320, 480), (390, 844), (568, 320), (768, 400), (1360, 900)]:
            with browser.new_page(viewport={"width": width, "height": height}) as page:
                key = f"{width}x{height}"
                rows[key] = run(page, f"http://127.0.0.1:{server.server_port}/components/field/")
                print(key, rows[key], flush=True)
        server.shutdown()
    return rows


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("site", type=Path, nargs="?", default=SITE)
    parser.add_argument("--baseline", type=Path)
    parser.add_argument("--report", type=Path)
    args = parser.parse_args()
    with sync_playwright() as p:
        browser = p.chromium.launch(executable_path=shutil.which("chromium"))
        report = {"chromium": browser.version}
        if args.baseline:
            report["baseline"] = measure(browser, args.baseline, baseline=True)
        report["candidate"] = measure(browser, args.site)
        browser.close()
    for row in report["candidate"].values():
        assert row == dict(home_visible=True, back_focus=True, section_back="windows", section_reload="windows"), row
    if args.report:
        args.report.write_text(json.dumps(report, indent=2) + "\n")
