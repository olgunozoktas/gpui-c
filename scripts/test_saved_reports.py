"""Check cross-topic saved reports, storage, focus and live control metadata."""
import argparse
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path
import re
import shutil
import threading

from playwright.sync_api import expect, sync_playwright
from test_performance_tabs import Handler, SITE, check_layout, check_selection


def check(browser, url, mobile, blocked=False):
    width = 320 if mobile else 1360
    page = browser.new_page(viewport={"width": width, "height": 800}, has_touch=mobile,
                            is_mobile=mobile and browser.browser_type.name != "firefox", reduced_motion="reduce")
    page.set_default_timeout(5000)
    errors, requests = [], []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.on("request", lambda request: requests.append(request.url))
    if blocked:
        page.add_init_script("""Object.defineProperty(window, "localStorage", {
            get() { throw new DOMException("Storage denied", "SecurityError"); }
        });""")
    toggle = page.locator("#report-saved")
    panel = page.locator("#saved-panel")
    save = page.locator("#save-current")
    items = page.locator("#saved-list")

    def activate(control):
        if mobile:
            control.tap()
        else:
            control.click()

    def metadata(control, key=None, value=None):
        expect(control).to_have_accessible_name(re.compile(r"\S"))
        if key:
            expect(control).to_have_attribute("aria-" + key, str(value).lower())
        assert control.evaluate("""(el, [key, value]) => {
            const d = el.dataset, state = JSON.parse(d.gpuiState);
            return d.gpuiId && d.gpuiAction && JSON.parse(d.gpuiActions).includes(d.gpuiAction) &&
                state.disabled === false && (!key || state[key] === value);
        }""", [key, value]), "Missing or stale saved-report metadata"

    def disclosure(opened):
        expect(panel).to_be_visible(visible=opened)
        metadata(toggle, "expanded", opened)

    def open_panel(pinned):
        activate(toggle)
        disclosure(True)
        metadata(save, "pressed", pinned)
        expect(save).to_be_in_viewport()
        check_layout(page)

    def escape():
        page.keyboard.press("Escape")
        disclosure(False)
        expect(toggle).to_be_focused()

    def row(fragment):
        link = items.locator(f'[data-gpui-id="saved-link-{fragment}"]')
        remove = items.locator(f'[data-gpui-id="saved-remove-{fragment}"]')
        expect(link).to_have_role("link")
        expect(link).to_have_attribute("href", "#" + fragment)
        expect(remove).to_have_role("button")
        for control in (link, remove):
            metadata(control)
        return link, remove

    try:
        start = url + "#inventory-profile"
        page.goto(start)
        check_selection(page, "web")
        disclosure(False)
        open_panel(False)
        activate(save)
        metadata(save, "pressed", True)
        link, _ = row("inventory-profile")
        link.focus()
        escape()
        expect(page).to_have_url(start)

        # The visible heading can change while the URL still names the prior report.
        page.locator("#table-cells").evaluate("el => el.scrollIntoView({block:'start', behavior:'instant'})")
        open_panel(False)
        activate(save)
        metadata(save, "pressed", True)
        row("table-cells")
        expect(items.get_by_role("link")).to_have_count(2)
        escape()
        expect(page).to_have_url(start)
        if not blocked:
            page.reload()
            disclosure(False)
        page.locator("#report-search").fill("combobox")
        page.locator("#report-search").press("Enter")
        expect(page).to_have_url(url + "#combobox")
        check_selection(page, "kit")
        open_panel(False)
        expect(items.get_by_role("link")).to_have_count(2)
        link, _ = row("inventory-profile")
        if mobile:
            link.tap()
        else:
            link.press("Enter")
        disclosure(False)
        expect(page).to_have_url(start)
        check_selection(page, "web")
        heading = page.locator("#inventory-profile")
        expect(heading).to_be_focused()
        expect(heading).to_be_in_viewport()

        open_panel(True)
        obsolete, remove = row("table-cells")
        stale_link, stale_remove = obsolete.element_handle(), remove.element_handle()
        activate(remove)
        expect(items.get_by_role("link")).to_have_count(1)
        metadata(save, "pressed", True)
        assert stale_link.evaluate("el => !el.isConnected")
        assert stale_remove.evaluate("el => !el.isConnected")
        stale_link.evaluate("el => el.click()")
        expect(page).to_have_url(start)
        disclosure(True)
        activate(save)
        metadata(save, "pressed", False)
        expect(items.get_by_role("link")).to_have_count(0)
        escape()

        # Save the same ID again. A detached removal button must not own the new entry.
        page.locator("#table-cells").evaluate("el => el.scrollIntoView({block:'start', behavior:'instant'})")
        open_panel(False)
        activate(save)
        stale_remove.evaluate("el => el.click()")
        stale_link.dispose()
        stale_remove.dispose()
        metadata(save, "pressed", True)
        _, remove = row("table-cells")
        activate(remove)
        metadata(save, "pressed", False)
        expect(items.get_by_role("link")).to_have_count(0)
        escape()
        if not blocked:
            page.reload()
            open_panel(False)
            expect(items.get_by_role("link")).to_have_count(0)
        assert not any("/wasm/" in req or ".wasm" in req or "/performance/live.js" in req for req in requests)
        assert not errors, errors
        print("Saved reports passed at", width, "with storage blocked" if blocked else "with reload")
    finally:
        page.close()


def check_landscape(browser, url):
    page = browser.new_page(viewport={"width": 640, "height": 360})
    try:
        page.goto(url + "#theme-paths")
        page.locator("#theme-toggle").click()
        page.locator("#report-saved").click()
        save = page.locator("#save-current")
        expect(save).to_contain_text(page.locator("#theme-paths").inner_text())
        expect(save).to_be_in_viewport()
        save.click()
        expect(page.locator("#saved-list a")).to_have_attribute("href", "#theme-paths")
        save.press("Escape")
        expect(page.locator("#theme-paths")).to_be_in_viewport()
        check_layout(page)
    finally:
        page.close()


def check_limits(browser, url):
    context = browser.new_context(viewport={"width": 390, "height": 720})
    page = context.new_page()
    try:
        page.goto(url + "#inventory-profile")
        toggle = page.locator("#report-saved")
        save = page.locator("#save-current")
        links = page.locator("#saved-list a")
        expect(toggle).to_be_visible()
        page.evaluate("""() => {
          const ids = [...document.querySelectorAll('.perf-panel h2[id]')]
            .map(el => el.id).filter(id => id !== "inventory-profile").slice(0, 13);
          localStorage.setItem('gpui-c.saved-reports.v1',
            JSON.stringify(['not-a-report', null, ids[0], ...ids]));
        }""")
        page.reload()
        expect(page.locator("#saved-count")).to_have_text("12")
        # A pending clipboard denial must not take over a newly opened panel.
        page.evaluate("""async () => {
          Object.defineProperty(navigator, "clipboard", {value:{
            writeText: () => new Promise((_, reject) => window.rejectWrite = reject)
          }});
          document.getElementById("report-share").click();
          const button = document.getElementById("report-saved");
          button.click();
          if (!JSON.parse(button.dataset.gpuiState).expanded) throw Error("Stale expanded state");
          window.rejectWrite(new Error("Permission denied"));
          await Promise.resolve();
        }""")
        expect(page.locator("#report-url")).to_be_hidden()
        expect(links).to_have_count(12)
        assert len(set(links.evaluate_all("links => links.map(link => link.hash)"))) == 12
        expect(save).to_be_disabled()
        page.locator("#saved-list button").first.click()
        expect(save).to_be_enabled()
        save.click()
        expect(links.last).to_have_attribute("href", "#inventory-profile")
        sibling = page.context.new_page()
        sibling.goto(url)
        expect(sibling.locator("#saved-count")).to_have_text("12")
        sibling.evaluate("localStorage.setItem('gpui-c.saved-reports.v1', 'invalid')")
        expect(links).to_have_count(0)
        expect(page.locator("#saved-count")).to_have_text("0")
        sibling.close()
        page.goto(url + "#bench-cpu")
        toggle.click()
        save.click()
        expect(links).to_have_attribute("href", "#bench-cpu")
        save.press("Escape")
        page.locator("#perf-tab-web").click()
        toggle.click()
        links.click()
        expect(page).to_have_url(url + "#bench-cpu")
        expect(page.locator("#bench-cpu")).to_be_focused()
        check_selection(page, "cpu")
        check_layout(page)
    finally:
        context.close()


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
            for mobile in (False, True):
                check(browser, url, mobile)
            check(browser, url, False, blocked=True)
            check_landscape(browser, url)
            check_limits(browser, url)
            browser.close()
        finally:
            server.shutdown()
