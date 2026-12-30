"""Exercise the generated performance page with and without JavaScript."""
import re
import shutil
import threading
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import expect, sync_playwright

SITE = Path(__file__).resolve().parents[1] / "_site"
KEYS = ("desktop", "cpu", "web", "agents", "kit", "live")


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def check_layout(page):
    page.evaluate("document.fonts.ready")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth"), (
        page.url, page.viewport_size
    )


def check_selection(page, selected):
    for key in KEYS:
        tab = page.locator(f"#perf-tab-{key}")
        panel = page.locator(f"#perf-panel-{key}")
        active = key == selected
        expect(tab).to_have_attribute("aria-selected", "true" if active else "false")
        expect(tab).to_have_js_property("tabIndex", 0 if active else -1)
        expect(tab).to_have_attribute("data-gpui-state", re.compile('"selected":' + str(active).lower()))
        expect(panel.locator(".perf-return")).to_have_attribute("data-gpui-id", "bench-return-" + key)
        expect(panel.locator(".perf-return")).to_have_attribute("data-gpui-action", "navigate")
        if active:
            expect(panel).to_be_visible()
        else:
            expect(panel).to_be_hidden()
    check_layout(page)


def check(browser, url, width):
    viewport = {"width": width, "height": 900}
    mobile = width == 390
    page = browser.new_page(viewport=viewport, has_touch=mobile, reduced_motion="reduce")
    page.set_default_timeout(5000)
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.on("console", lambda msg: errors.append(msg.text) if msg.type == "error" else None)
    requests = []
    page.on("request", lambda req: requests.append(req.url) if "/wasm/" in req.url or "/performance/live.js" in req.url else None)
    page.goto(url)
    tabs = page.locator("#perf-tabs")
    expect(tabs).to_have_role("tablist")
    expect(tabs).to_have_accessible_name(re.compile(r"\S"))
    expect(tabs.get_by_role("tab")).to_have_count(len(KEYS))
    for key in KEYS:
        tab = tabs.locator(f"#perf-tab-{key}")
        expect(tab).to_have_accessible_name(re.compile(r"\S"))
        expect(tab).to_have_attribute("aria-controls", f"perf-panel-{key}")
        panel = page.locator(f"#perf-panel-{key}")
        expect(panel).to_have_role("tabpanel")
        expect(panel).to_have_attribute("aria-labelledby", f"perf-tab-{key}")
    check_selection(page, "desktop")

    for key in (*KEYS[1:], "desktop"):
        tab = tabs.locator(f"#perf-tab-{key}")
        if mobile:
            tab.tap()
        else:
            tab.click()
        expect(page).to_have_url(url + "#bench-" + key)
        check_selection(page, key)
        expect(tab).to_have_attribute("data-gpui-state", re.compile('"selected":true'))
        if key == "kit":
            assert not requests
            for slug in ("accordion", "dialog"):
                replay = page.locator(f'[data-gpui-id="{slug}-replay-toggle"]')
                expect(replay).to_have_attribute("data-gpui-action", "toggle")
                expect(replay).to_have_attribute("data-gpui-state", re.compile('"expanded":false'))
                replay.press("Enter")
                expect(replay).to_have_attribute("data-gpui-state", re.compile('"expanded":true'))
                expect(page.locator(f'[data-gpui-scope="{slug}-replay"] pre')).to_be_visible()
                replay.press("Space")
                expect(replay).to_have_attribute("data-gpui-state", re.compile('"expanded":false'))
            assert not requests
            jump = page.locator("#perf-panel-kit .report-jump input")
            jump.fill("combobox")
            jump.press("Enter")
            expect(page.locator("#combobox")).to_be_focused()
            expect(page.locator("#combobox")).to_be_in_viewport()
            page.locator("#perf-panel-kit .perf-return").click()
            expect(tab).to_be_focused()
            expect(tab).to_be_in_viewport()
            expect(page).to_have_url(url + "#bench-kit")
        if key == "live":
            expect(page.locator("#variant-toggle")).to_be_visible()
            run = page.locator("#btn-run-benchmarks")
            expect(run).to_be_enabled(timeout=15000)
            run.click()
            expect(page.locator("#bench-output")).to_contain_text("Dashboard 40 frames")
            expect(page.locator("#local-blend")).to_be_visible()
            assert page.locator("#local-blend rect").evaluate_all(
                "els => els.length === 2 && Math.max(...els.map(el => parseFloat(el.getAttribute('width')))) === 100"
            )
    expect(page.locator("#variant-toggle")).to_be_hidden()

    tabs.locator("#perf-tab-desktop").focus()
    for command, key in (
        ("ArrowRight", "cpu"), ("End", "live"), ("ArrowRight", "desktop"),
        ("ArrowLeft", "live"), ("Home", "desktop"),
    ):
        page.keyboard.press(command)
        expect(tabs.locator(f"#perf-tab-{key}")).to_be_focused()
        check_selection(page, key)

    assert len(requests) == 4 and len(set(requests)) == 4, requests
    requests.clear()
    # Exercise a fresh arrival, same-document navigation and history traversal.
    page.goto("about:blank")
    for fragment, key in (("win32-tabs", "desktop"), ("kit-drawer", "kit"), ("period-months", "kit"), ("period-keys", "kit"), ("scale-cache", "kit"), ("kit-payload", "kit"), ("rating-delivery", "kit"), ("rating-input", "kit"), ("range-input", "kit"), ("split-resize", "kit"), ("otp-edits", "kit"), ("otp-input", "kit"), ("code-paste", "kit"), ("gallery-fields", "kit"), ("field-codes", "kit"), ("task-errors", "kit"), ("task-focus", "kit"), ("task-mutation", "kit"), ("task-reveal", "kit"), ("saved-reports", "web"), ("saved-edits", "web"), ("saved-open", "web"), ("report-combo", "web"), ("report-sharing", "web"), ("finder-cost", "web"), ("inventory-profile", "web"), ("table-lookup", "agents"), ("table-scroll", "web"), ("table-jumps", "web"), ("table-cells", "web"), ("table-seek", "web"), ("showcase-work", "web"), ("kit-cache", "kit"), ("report-updates", "web"), ("docs-search", "web"), ("core-drawer", "web"), ("catalog-startup", "web"), ("guide-startup", "web"), ("wide-redraw", "web"), ("catalog-restore", "web"), ("viewer-wait", "web"), ("viewer-pairs", "web"), ("theme-paths", "web"), ("theme-history", "web"), ("theme-restore", "web"), ("docs-scripts", "web"), ("scene-mount", "web"), ("dashboard-lifecycle", "web"), ("opt18-isolated", "web"), ("worker-pairs", "web"), ("seek-clock", "web"), ("dashboard-idle", "web"), ("combobox", "kit"), ("upstream", "cpu")):
        page.goto(url + "#" + fragment)
        expect(page).to_have_url(url + "#" + fragment)
        check_selection(page, key)
        expect(page.locator(f"#perf-panel-{key} #{fragment}")).to_be_visible()
        if fragment == "catalog-restore":
            assert page.evaluate("""() => {
              const figures = [...document.querySelectorAll('figure[data-gpui-scope^="plot-"]')];
              return figures.length >= 47 && figures.every(fig => {
                const scope = fig.dataset.gpuiScope;
                const link = fig.querySelector('a[data-gpui-part="samples"]');
                const id = scope + "-samples";
                return link && link.dataset.gpuiId === id &&
                  document.querySelectorAll('[data-gpui-id="' + id + '"]').length === 1 &&
                  link.dataset.gpuiAction === "navigate" && link.dataset.gpuiComponent === "link" &&
                  link.dataset.gpuiActions === '["navigate"]' &&
                  JSON.parse(link.dataset.gpuiState).disabled === false &&
                  link.getAttribute("href").endsWith(".json");
              });
            }""")
            chart = page.locator("#catalog-restore + figure")
            expect(chart.locator(".plot-row")).to_have_count(4)
            expect(chart.locator("a")).to_have_attribute("data-gpui-action", "navigate")
            expect(chart.locator("a")).to_have_attribute("href", "catalog-restore.json")
            check_layout(page)
        if fragment == "scene-mount":
            chart = page.locator("#scene-mount + figure")
            expect(chart.locator(".plot-row")).to_have_count(4)
            toggle = chart.locator("summary")
            expect(toggle).to_have_attribute("data-gpui-action", "toggle")
            expect(chart.locator("a")).to_have_attribute("data-gpui-action", "navigate")
            toggle.press("Enter")
            expect(toggle).to_have_attribute("data-gpui-state", re.compile('"expanded":true'))
            expect(chart.locator("tbody tr:visible")).to_have_count(2)
            check_layout(page)
            toggle.press("Enter")
        if fragment == "dashboard-lifecycle":
            chart = page.locator("#dashboard-lifecycle + figure")
            expect(chart.locator(".plot-row")).to_have_count(8)
            expect(chart.locator("tbody tr:visible")).to_have_count(4)
            toggle = chart.locator("summary")
            expect(toggle).to_have_attribute("data-gpui-action", "toggle")
            expect(chart.locator('[data-gpui-id="lifecycle-source"]')).to_have_attribute("data-gpui-action", "navigate")
            toggle.press("Enter")
            expect(toggle).to_have_attribute("data-gpui-state", re.compile('"expanded":true'))
            expect(chart.locator("tbody tr:visible")).to_have_count(10)
            check_layout(page)
            toggle.press("Enter")
            expect(toggle).to_have_attribute("data-gpui-state", re.compile('"expanded":false'))
        if fragment == "opt18-isolated":
            chart = page.locator("#opt18-isolated + figure")
            expect(chart.locator(".plot-row")).to_have_count(12)
            toggle = chart.locator("summary")
            expect(toggle).to_have_attribute("data-gpui-action", "toggle")
            expect(chart.locator('[data-gpui-id="opt18-samples"]')).to_have_attribute("data-gpui-action", "navigate")
            toggle.press("Enter")
            expect(toggle).to_have_attribute("data-gpui-state", re.compile('"expanded":true'))
            expect(chart.locator("tbody tr:visible")).to_have_count(8)
            check_layout(page)
            toggle.press("Enter")
            expect(toggle).to_have_attribute("data-gpui-state", re.compile('"expanded":false'))
    page.go_back()
    expect(page).to_have_url(url + "#combobox")
    check_selection(page, "kit")
    assert not requests, requests
    assert not errors, (width, errors)
    page.close()

    page = browser.new_page(viewport=viewport, java_script_enabled=False)
    page.goto(url)
    for key in KEYS:
        expect(page.locator(f"#perf-panel-{key}")).to_be_visible()
    check_layout(page)
    page.close()
    print("Performance tabs passed at", width, flush=True)


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser()
    parser.add_argument("--site", type=Path, default=SITE)
    SITE = parser.parse_args().site
    handler = partial(Handler, directory=str(SITE))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = p.chromium.launch(executable_path=shutil.which("chromium"))
        for width in (320, 390, 1360):
            check(browser, f"http://127.0.0.1:{server.server_port}/performance/", width)
        browser.close()
        server.shutdown()
