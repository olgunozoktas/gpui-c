"""Check Saved report focus, identity and agent actions across real storage events."""
import argparse
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path
import shutil
import threading

from playwright.sync_api import expect, sync_playwright
from test_performance_tabs import Handler, SITE, check_layout, check_selection


def check_hit(control):
    expect(control).to_be_in_viewport()
    assert control.evaluate("""el => {
        const r = el.getBoundingClientRect();
        return el.contains(document.elementFromPoint(r.x + r.width / 2, r.y + r.height / 2));
    }"""), (control, control.bounding_box())


def check_stale_actions(browser, url):
    page = browser.new_page(reduced_motion="reduce")
    try:
        page.goto(url + "#inventory-profile")
        page.locator("#report-saved").click()
        page.locator("#save-current").click()
        expect(page.locator("#saved-count")).to_have_text("1")
        page.evaluate("""() => {
            const panel = document.getElementById("saved-panel");
            const list = document.getElementById("saved-list");
            const row = list.firstElementChild;
            const snapshot = () => JSON.stringify([
                location.href, history.length, document.activeElement?.dataset.gpuiId,
                localStorage.getItem("gpui-c.saved-reports.v1"), panel.hidden,
                document.getElementById("saved-count").textContent
            ]);
            for (const selector of ["#report-saved", "#save-current", "#saved-list a", "#saved-list button"]) {
                const el = document.querySelector(selector);
                const cases = [[el,"data-gpui-action","obsolete"], [el,"data-gpui-id","obsolete"],
                    [el.parentElement,"aria-hidden","true"], [el.parentElement,"inert",""]];
                if (el.localName === "a") cases.push([el,"href","#table-cells"]);
                else cases.push([el,"disabled",""]);
                for (const [node, key, value] of cases) {
                    const old = node.getAttribute(key);
                    node.setAttribute(key, value);
                    const before = snapshot();
                    const accepted = el.dispatchEvent(new MouseEvent("click", {bubbles:true,cancelable:true}));
                    if ((el.localName === "a" && accepted) || before !== snapshot() || row !== list.firstElementChild)
                        throw Error(selector + " accepted stale " + key);
                    if (old === null) node.removeAttribute(key);
                    else node.setAttribute(key, old);
                }
            }
        }""")
        page.keyboard.press("Escape")
        expect(page.locator("#saved-panel")).to_be_hidden()
        page.evaluate("""() => {
            for (const el of document.querySelectorAll("#saved-list a,#saved-list button,#save-current"))
                el.click();
        }""")
        expect(page.locator("#saved-count")).to_have_text("1")
        expect(page).to_have_url(url + "#inventory-profile")
    finally:
        page.close()


def check_private_edits(browser, url):
    context = browser.new_context(reduced_motion="reduce")
    page = context.new_page()
    writer = context.new_page()
    try:
        writer.goto(url)
        page.goto(url + "#inventory-profile")
        page.locator("#report-saved").click()
        save = page.locator("#save-current")
        page.evaluate("""() => {
            const write = Storage.prototype.setItem;
            Storage.prototype.setItem = function(...args) {
                Storage.prototype.setItem = write;
                throw new DOMException("Quota exceeded", "QuotaExceededError");
            };
        }""")
        save.click()
        expect(page.locator("#saved-note")).to_contain_text("Storage unavailable")
        other = ["table-cells", "combobox"]
        writer.evaluate("ids => localStorage.setItem('gpui-c.saved-reports.v1', JSON.stringify(ids))", other)
        row = page.locator("#saved-list button")
        expect(row).to_have_count(1)
        row.evaluate("""el => {
            const id = el.dataset.gpuiId;
            el.dataset.gpuiId = "obsolete";
            el.click();
            el.dataset.gpuiId = id;
            el.setAttribute("aria-disabled", "true");
            el.click();
            el.removeAttribute("aria-disabled");
        }""")
        expect(row).to_have_count(1)
        row.click()
        expect(row).to_have_count(0)
        assert writer.evaluate("JSON.parse(localStorage.getItem('gpui-c.saved-reports.v1'))") == other
        page.reload()
        page.locator("#report-saved").click()
        expect(row).to_have_count(2)
        # A delete and re-add observed while closed must retire the original action.
        old = row.first.element_handle()
        page.keyboard.press("Escape")
        writer.evaluate("localStorage.clear()")
        expect(page.locator("#saved-count")).to_have_text("0")
        writer.evaluate("ids => localStorage.setItem('gpui-c.saved-reports.v1', JSON.stringify(ids))", other)
        expect(page.locator("#saved-count")).to_have_text("2")
        page.locator("#report-saved").click()
        assert old.evaluate("el => !el.isConnected")
        old.evaluate("el => el.click()")
        expect(row).to_have_count(2)
        expect(page).to_have_url(url + "#inventory-profile")
        # A read denial during an open panel must change the visible notice
        # immediately, even if the next click would be able to write.
        page.evaluate("""() => {
            const read = Storage.prototype.getItem;
            Storage.prototype.getItem = function(key) {
                if (key !== "gpui-c.saved-reports.v1") return read.call(this, key);
                Storage.prototype.getItem = read;
                throw new DOMException("Denied", "SecurityError");
            };
        }""")
        writer.evaluate("localStorage.clear()")
        expect(page.locator("#saved-note")).to_contain_text("Storage unavailable")
        row.first.click()
        expect(row).to_have_count(1)
        assert writer.evaluate("localStorage.getItem('gpui-c.saved-reports.v1')") is None
    finally:
        context.close()


def check_reopening(page, writer, ids):
    toggle = page.locator("#report-saved")
    panel = page.locator("#saved-panel")
    rows = page.locator("#saved-list")
    writer.evaluate("ids => localStorage.setItem('gpui-c.saved-reports.v1', JSON.stringify(ids))", ids)
    expect(page.locator("#saved-count")).to_have_text(str(len(ids)))
    expect(panel).to_be_hidden()
    expect(rows.locator(":scope > *")).to_have_count(0)

    # A single script runs before the metadata observer can repair any missing updates.
    toggle.evaluate("""button => {
        const state = el => JSON.parse(el.dataset.gpuiState);
        const save = document.getElementById("save-current");
        const list = document.getElementById("saved-list");
        button.click();
        if (!state(button).expanded || state(save).disabled || state(save).pressed)
            throw Error("Stale Saved controls on open");
        save.click();
        const [link, remove] = list.lastElementChild.children;
        if (!state(save).pressed || state(link).current !== "location" ||
            !link.dataset.gpuiAction || !remove.dataset.gpuiAction || state(remove).disabled !== false)
            throw Error("New Saved controls not ready on click");
        remove.click();
        if (state(save).pressed !== false || link.isConnected || remove.isConnected)
            throw Error("Stale controls after removal");
    }""")
    expect(rows.locator("a")).to_have_count(len(ids))
    for key in ("Enter", "Space"):
        rows.locator("a").last.focus()
        assert panel.evaluate("el => el.scrollTop > 0"), "Last link should scroll the short panel"
        page.keyboard.press("Escape")
        expect(toggle).to_be_focused()
        expect(panel).to_be_hidden()
        page.keyboard.press(key)
        expect(panel).to_be_visible()
        expect(panel).to_have_js_property("scrollTop", 0)
        check_hit(page.locator("#save-current"))
    page.keyboard.press("Escape")
    expect(panel).to_be_hidden()


def check(browser, url, landscape):
    viewport = {"width": 568, "height": 320} if landscape else {"width": 1360, "height": 900}
    context = browser.new_context(viewport=viewport, has_touch=landscape, reduced_motion="reduce",
                                  is_mobile=landscape and browser.browser_type.name != "firefox")
    context.set_default_timeout(5000)
    errors, requests = [], []
    context.on("request", lambda request: requests.append(request.url))
    writer = context.new_page()
    page = context.new_page()
    for tab in (writer, page):
        tab.on("pageerror", lambda error: errors.append(str(error)))
    start = url + "#inventory-profile"
    panel = page.locator("#saved-panel")
    toggle = page.locator("#report-saved")
    save = page.locator("#save-current")
    rows = page.locator("#saved-list")

    def control(kind, fragment):
        return rows.locator(f'[data-gpui-id="saved-{kind}-{fragment}"]')

    def verify(ids):
        expect(panel).to_be_visible()
        expect(toggle).to_have_attribute("aria-expanded", "true")
        expect(page.locator("#saved-count")).to_have_text(str(len(ids)))
        assert rows.evaluate("""(list, ids) => {
            const controls = [...list.querySelectorAll("a, button")];
            return controls.length === 2 * ids.length && controls.every((el, i) => {
                const id = ids[Math.floor(i / 2)], d = el.dataset;
                const kind = i % 2 ? "remove" : "link";
                return d.gpuiId === "saved-" + kind + "-" + id &&
                    (i % 2 ? el.localName === "button" : el.hash === "#" + id) &&
                    d.gpuiAction && JSON.parse(d.gpuiActions).includes(d.gpuiAction) &&
                    JSON.parse(d.gpuiState).disabled === false;
            });
        }""", ids), ids
        expect(page).to_have_url(start)
        assert page.evaluate("history.length") == history_length

    def edit(ids):
        # Retain actual node references across the asynchronous storage notification.
        old = rows.evaluate_handle("""list => new Map([...list.querySelectorAll("a, button")]
            .map(el => [el.dataset.gpuiId, el]))""")
        writer.evaluate("""ids => {
            if (ids.length) localStorage.setItem("gpui-c.saved-reports.v1", JSON.stringify(ids));
            else localStorage.clear();
        }""", ids)
        page.wait_for_function("""ids => {
            const links = [...document.querySelectorAll("#saved-list a")];
            return links.length === ids.length && links.every((a, i) => a.hash === "#" + ids[i]);
        }""", arg=ids)
        assert rows.evaluate("""(list, old) => [...list.querySelectorAll("a, button")].every(el =>
            !old.has(el.dataset.gpuiId) || old.get(el.dataset.gpuiId) === el)""", old), "Survivor replaced"
        old.dispose()
        verify(ids)

    def focused(kind, fragment):
        current = control(kind, fragment)
        expect(current).to_be_focused()
        check_hit(current)

    try:
        writer.goto(url)
        initial = writer.locator(".perf-panel h2[id]").evaluate_all("""hs => hs.map(h => h.id)
            .filter(id => id !== "inventory-profile").slice(0, 12)""")
        assert len(initial) == 12
        writer.evaluate("ids => localStorage.setItem('gpui-c.saved-reports.v1', JSON.stringify(ids))", initial)
        page.goto(start)
        page.bring_to_front()
        history_length = page.evaluate("history.length")
        expect(page.locator("#saved-count")).to_have_text("12")
        expect(rows.locator(":scope > *")).to_have_count(0)
        if landscape:
            page.route("**/zoom.css", lambda route: route.fulfill(
                content_type="text/css", body="html {font-size:150% !important}"))
            page.add_style_tag(url=url + "zoom.css")
            expect(page.locator("html")).to_have_css("font-size", "24px")
            page.locator("#inventory-profile").evaluate("el => el.scrollIntoView({behavior:'instant'})")
            toggle.tap()
        else:
            toggle.click()
        verify(initial)
        expect(save).to_be_disabled()
        check_layout(page)

        # Retain the original controls while an entire open subtree leaves its owner.
        # A detached list still owns its rows, and a moved list is still connected.
        for subtree in (panel, rows):
            for move in ("detach", "reparent"):
                for selector in ("button", "a"):
                    subtree.evaluate("""(node, [move, selector]) => {
                        const control = node.querySelector("#saved-list " + selector);
                        const slot = document.createComment("saved subtree");
                        node.replaceWith(slot);
                        if (move === "reparent") document.body.append(node);
                        control.click();
                        slot.replaceWith(node);
                    }""", [move, selector])
                    verify(initial)
                    assert writer.evaluate("JSON.parse(localStorage.getItem('gpui-c.saved-reports.v1'))") == initial

        for kind in ("link", "remove"):
            victim = initial[5]
            link = control("link", victim).element_handle()
            remove = control("remove", victim).element_handle()
            control(kind, victim).focus()
            focused(kind, victim)
            remaining = initial[1:]
            edit(remaining)
            expect(save).to_be_enabled()
            focused(kind, victim)
            # Retaining a detached Save selection button must not change storage.
            save.evaluate("""control => {
                const slot = document.createComment("toggle");
                control.replaceWith(slot);
                control.click();
                slot.replaceWith(control);
            }""")
            verify(remaining)
            assert writer.evaluate("JSON.parse(localStorage.getItem('gpui-c.saved-reports.v1'))") == remaining
            # Move the focused row well outside its former scroll position.
            reordered = [id_ for id_ in remaining if id_ != victim]
            position = 1 if kind == "link" else len(reordered)
            reordered.insert(position, victim)
            labels = save.evaluate_handle("el => [...el.children].map(child => child.firstChild)")
            edit(reordered)
            assert save.evaluate("""(el, labels) =>
                labels.every((label, i) => el.children[i].firstChild === label)""", labels)
            labels.dispose()
            focused(kind, victim)
            reordered.pop(position)
            edit(reordered)
            focused(kind, reordered[min(position, len(reordered) - 1)])
            for stale in (link, remove):
                assert stale.evaluate("el => !el.isConnected")
            edit(initial)
            for stale in (link, remove):
                assert stale.evaluate("el => !el.isConnected")
                stale.evaluate("el => el.click()")
                stale.evaluate("""old => {
                    const live = document.querySelector('[data-gpui-id="' + old.dataset.gpuiId + '"]');
                    const current = live.parentElement, retired = old.parentElement;
                    current.replaceWith(retired);
                    try { old.click(); } finally { retired.replaceWith(current); }
                }""")
                stale.dispose()
            verify(initial)
            assert writer.evaluate("JSON.parse(localStorage.getItem('gpui-c.saved-reports.v1'))") == initial
            control(kind, victim).focus()
            edit([])
            expect(save).to_be_focused()
            check_hit(save)
            if kind == "link":
                edit(initial)

        page.keyboard.press("Escape")
        expect(panel).to_be_hidden()
        expect(toggle).to_be_focused()
        if landscape:
            check_reopening(page, writer, initial[:-1])
        expect(page).to_have_url(start)
        check_selection(page, "web")
        assert not [r for r in requests if "/wasm/" in r or ".wasm" in r or "/performance/live.js" in r]
        assert not errors, errors
        print("Saved edits passed", viewport, flush=True)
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
            check_stale_actions(browser, url)
            check_private_edits(browser, url)
            for landscape in (False, True):
                check(browser, url, landscape)
            browser.close()
        finally:
            server.shutdown()
