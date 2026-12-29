"""Check keyboard navigation and live controls at both inbox benchmark sizes."""
from playwright.sync_api import expect


def check_inbox_long(page):
    page.evaluate("""async () => {
        const {mountInbox} = await import("./inbox.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.className = "gk";
        const items = Array.from({length:11}, (_,i) => ({key:"a"+i, title:"Title"}));
        try {
            for (const [options, expected] of [[{}, "visible"], [{deferOffscreen:true}, "auto"]]) {
                const app = mountInbox(host, {items, pageSize:11, ...options});
                const row = app.root.querySelector("li:last-child");
                if (getComputedStyle(row).contentVisibility !== expected ||
                    app.root.dataset.gpuiLayout !== (options.deferOffscreen ? "deferred" : undefined))
                    throw Error("Incorrect layout policy");
                app.destroy();
            }
            let rejected = false;
            try { mountInbox(host, {items, deferOffscreen:"false"}); }
            catch (error) { rejected = error instanceof TypeError; }
            if (!rejected || host.firstChild) throw Error("Invalid layout accepted");
        } finally { host.remove(); }
    }""")
    for size in (10, 50):
        for mode in ("light", "dark"):
            _check_pages(page, size, mode)


def _check_pages(page, size, mode):
    fixture = page.evaluate_handle("""async ([pageSize, mode]) => {
        const {mountInbox} = await import("./inbox.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.id = "long-inbox";
        host.className = "gk";
        host.dir = "rtl";
        host.dataset.mode = mode;
        host.style.cssText = "position:fixed;inset:10px auto auto 10px;width:320px;height:80vh;overflow:auto;z-index:9999";
        const items = Array.from({length:2 * pageSize}, (_, i) => ({
            key:"k" + i, title:"PrivateTitle" + "x".repeat(42) + i,
            detail:"PrivateDetail " + "تفاصيل ".repeat(8), time:"PrivateTime" + i
        }));
        const inbox = mountInbox(host, {id:"long", items, pageSize, deferOffscreen:true});
        return {host, inbox, stale:inbox.root.querySelector("li:last-child button")};
    }""", [size, mode])
    host = page.locator("#long-inbox")
    rows = host.locator("li button")
    prev = host.locator("button[data-gpui-action=prev]")
    next_page = host.locator("button[data-gpui-action=next]")

    def check(number, read=None):
        state, keys = host.evaluate("""host => {
            const root = host.querySelector("[data-gpui-scope=long]");
            const keys = [];
            for (const button of root.querySelectorAll("button")) {
                const d = button.dataset;
                const state = JSON.parse(d.gpuiState);
                const action = d.gpuiAction;
                const id = "long:" + action + (d.item ? ":" + d.item : "");
                if (d.gpuiId !== id || !d.gpuiComponent ||
                    !JSON.parse(d.gpuiActions).includes(action) ||
                    state.disabled !== button.disabled ||
                    Object.values(d).some(value => value.includes("Private")))
                    throw Error("Invalid inbox metadata for " + id);
                if (action === "toggle")
                    keys.push([d.item, state.pressed, button.getAttribute("aria-pressed")]);
            }
            return [JSON.parse(root.dataset.gpuiState), keys];
        }""")
        assert state == dict(filter="all", total=2 * size, unread=2 * size - int(read is not None),
                             page=number, pages=2), state
        assert keys == [[f"k{i}", i == read, str(i == read).lower()]
                        for i in range((number - 1) * size, number * size)]
        expect(prev).to_be_enabled(enabled=number == 2)
        expect(next_page).to_be_enabled(enabled=number == 1)

    def check_focus():
        expect(rows.last).to_be_focused()
        expect(host.locator("li").last).to_have_css("content-visibility", "visible")
        expect(rows.last).to_be_in_viewport(ratio=0.99)
        assert rows.last.evaluate("""button => {
            const host = button.closest("#long-inbox");
            const rect = button.getBoundingClientRect();
            const top = host.getBoundingClientRect().top;
            return host.scrollWidth <= host.clientWidth && rect.width > 0 && rect.height > 0 &&
                rect.top >= top - 1 && rect.bottom <= top + host.clientHeight + 1 &&
                button.contains(document.elementFromPoint(rect.x + rect.width/2, rect.y + rect.height/2));
        }"""), (size, mode)

    try:
        check(1)
        expect(host.locator("li").nth(9)).to_have_css("content-visibility", "visible")
        expected = "auto" if size > 10 else "visible"
        expect(host.locator("li").last).to_have_css("content-visibility", expected)
        if size == 50 and mode == "dark":
            try:
                page.emulate_media(media="print")
                expect(host.locator("li").last).to_have_css("content-visibility", "visible")
            finally:
                page.emulate_media(media="screen")
        rows.nth(size - 2).press("Tab")
        check_focus()
        page.keyboard.press("Tab")
        expect(next_page).to_be_focused()
        page.keyboard.press("Enter")
        expect(prev).to_be_focused()
        check(2)
        page.keyboard.press("Shift+Tab")
        check_focus()
        page.keyboard.press("Space")
        check_focus()
        check(2, 2 * size - 1)
        page.keyboard.press("Tab")
        expect(prev).to_be_focused()
        page.keyboard.press("Enter")
        expect(next_page).to_be_focused()
        # Reinsert the old button at its original slot with the same key.
        fixture.evaluate("""({inbox, stale}) => {
            const live = inbox.root.querySelector("li:last-child button");
            if (stale.isConnected) throw Error("Retained stale row");
            stale.click();
            live.before(stale);
            stale.click();
            stale.remove();
        }""")
        check(1, 2 * size - 1)
        page.keyboard.press("Enter")
        check(2, 2 * size - 1)
    finally:
        fixture.evaluate("f => { f.inbox.destroy(); f.host.remove(); }")
        fixture.dispose()
