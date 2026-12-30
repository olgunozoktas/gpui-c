"""Exercise topic-scoped report comboboxes on the generated performance page."""
import argparse
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path
import re
import shutil
import threading

from playwright.sync_api import expect, sync_playwright
from test_performance_tabs import Handler, SITE, check_layout, check_selection


def check_topic(page, url, key, activate):
    activate(page.locator(f"#perf-tab-{key}"))
    check_selection(page, key)
    panel = page.locator(f"#perf-panel-{key}")
    headings = panel.locator("h2[id]").evaluate_all("hs => hs.map(h => [h.id, h.textContent.trim()])")
    jump = panel.locator(".report-jump")
    field = jump.locator('input[role="combobox"]')
    menu = jump.locator('[role="listbox"]')
    options = menu.get_by_role("option")
    expect(field).to_have_accessible_name(re.compile(r"\S"))
    expect(field).to_have_attribute("data-gpui-id", "bench-jump-" + key)
    expect(field).to_have_attribute("aria-autocomplete", "list")

    def expanded(opened):
        expect(menu).to_be_visible(visible=opened)
        expect(field).to_have_attribute("aria-expanded", str(opened).lower())
        assert field.evaluate("""(el, open) => {
            const d = el.dataset, state = JSON.parse(d.gpuiState);
            return state.expanded === open && !state.disabled && d.gpuiAction &&
                JSON.parse(d.gpuiActions).includes(d.gpuiAction);
        }""", opened)
        if opened:
            expect(field).to_be_focused()
            expect(field).to_have_attribute("aria-controls", menu.get_attribute("id"))
        else:
            expect(field).to_have_value("")
            assert not field.get_attribute("aria-activedescendant")

    def active(index):
        option = options.nth(index)
        expect(option).to_have_attribute("aria-selected", "true")
        expect(field).to_have_attribute("aria-activedescendant", option.get_attribute("id"))
        expect(field).to_be_focused()
        expect(option).to_be_in_viewport()
        assert option.evaluate("el => JSON.parse(el.dataset.gpuiState).selected === true")

    def landed(fragment):
        expect(page).to_have_url(url + "#" + fragment)
        target = panel.locator("#" + fragment)
        expect(target).to_be_focused()
        expect(target).to_be_in_viewport()
        expanded(False)

    expanded(False)
    activate(field)
    expanded(True)
    expect(options).to_have_count(len(headings))
    assert options.evaluate_all("""els => els.map(el => {
        const d = el.dataset;
        return d.gpuiAction && JSON.parse(d.gpuiActions).includes(d.gpuiAction) &&
            [d.gpuiId, el.textContent.trim()];
    })""") == [["bench-option-" + fragment, title] for fragment, title in headings]
    check_layout(page)
    expect(field).to_be_in_viewport(ratio=0.99)
    expect(menu).to_be_in_viewport(ratio=0.99)
    active(0)
    field.press("ArrowUp")
    active(len(headings) - 1)
    field.press("Escape")
    expanded(False)
    expect(field).to_be_focused()
    field.press("ArrowDown")
    expanded(True)
    active(0)
    field.press("ArrowDown")
    active(1)
    field.press("ArrowUp")
    active(0)
    field.press("ArrowDown")
    field.press("Enter")
    landed(headings[1][0])

    activate(field)
    fragment, title = headings[2]
    field.fill(title.upper())
    expanded(True)
    expect(options).to_have_count(1)
    expect(options.first).to_contain_text(title)
    field.press("Enter")
    landed(fragment)

    activate(field)
    field.fill("private-unmatched-85904")
    expect(options).to_have_count(0)
    status = jump.get_by_role("status")
    expect(status).to_contain_text(re.compile("no matches", re.I))
    expect(status).to_be_in_viewport()
    assert not field.get_attribute("aria-activedescendant")
    assert "private-unmatched" not in field.get_attribute("data-gpui-state")
    field.press("Enter")
    expect(page).to_have_url(url + "#" + fragment)
    field.press("Escape")
    expanded(False)
    expect(field).to_be_focused()

    activate(field)
    target = max((fragment for fragment, _ in headings), key=len)
    field.fill(target)
    expanded(True)
    expect(options.first).to_have_attribute("data-gpui-id", "bench-option-" + target)
    assert options.count() < len(headings)
    activate(options.first)
    landed(target)


def check_rotation(browser, url):
    page = browser.new_page(viewport={"width": 320, "height": 568}, reduced_motion="reduce")
    try:
        page.goto(url + "#bench-web")
        field = page.locator("#jump-web")
        field.press("ArrowUp")
        for width, height in ((568, 320), (480, 280), (390, 760)):
            page.set_viewport_size({"width": width, "height": height})
            page.wait_for_function("""([w,h]) => {
              if (innerWidth !== w || innerHeight !== h) return false;
              const field = document.getElementById("jump-web");
              const row = document.getElementById(field.getAttribute("aria-activedescendant"));
              return [field, row].every(el => {
                if (!el) return false;
                const r = el.getBoundingClientRect();
                return el.contains(document.elementFromPoint(r.x + r.width/2, r.y + r.height/2));
              });
            }""", arg=[width, height], timeout=5000)
    finally:
        page.close()


def check_fallback(browser, url):
    page = browser.new_page(reduced_motion="reduce")
    try:
        page.route("**/performance/finder.js*", lambda route: route.abort())
        page.goto(url + "#bench-kit")
        menu = page.locator("select#jump-kit")
        expect(menu).to_be_visible()
        menu.select_option("combobox")
        expect(page).to_have_url(url + "#combobox")
        expect(page.locator("#combobox")).to_be_focused()
    finally:
        page.close()


def check(browser, url, width, height):
    touch = width < 700
    page = browser.new_page(viewport={"width": width, "height": height}, has_touch=touch,
                            is_mobile=touch and browser.browser_type.name != "firefox", reduced_motion="reduce")
    page.set_default_timeout(5000)
    errors, requests = [], []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.on("request", lambda request: requests.append(request.url))

    def activate(control):
        if touch:
            control.tap()
        else:
            control.click()

    try:
        page.goto(url)
        keys = page.locator(".perf-panel:has(.report-jump)").evaluate_all(
            "ps => ps.map(p => p.id.slice('perf-panel-'.length))")
        assert {"web", "agents", "kit"} <= set(keys) and "live" not in keys, keys
        theme = page.locator("html").get_attribute("data-theme")
        for change in (False, True):
            if change:
                activate(page.locator("#theme-toggle"))
                expect(page.locator("html")).not_to_have_attribute("data-theme", theme)
            for key in keys:
                check_topic(page, url, key, activate)
        assert not [r for r in requests if "/wasm/" in r or ".wasm" in r or "/performance/live.js" in r]
        assert not errors, errors
        print(width, height, keys, "both themes passed", flush=True)
    finally:
        page.close()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--site-dir", type=Path, default=SITE)
    parser.add_argument("--browser", choices=("chromium", "firefox", "webkit"), default="chromium")
    args = parser.parse_args()
    handler = partial(Handler, directory=str(args.site_dir))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            exe = shutil.which("chromium") if args.browser == "chromium" else None
            browser = getattr(pw, args.browser).launch(executable_path=exe)
            print(args.browser, browser.version, flush=True)
            url = f"http://127.0.0.1:{server.server_port}/performance/"
            check_rotation(browser, url)
            check_fallback(browser, url)
            for width, height in ((1360, 900), (320, 800), (568, 320)):
                check(browser, url, width, height)
            browser.close()
        finally:
            server.shutdown()
