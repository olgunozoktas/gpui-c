"""Exercise inbox navigation, live control metadata and isolated mounts."""
from playwright.sync_api import expect


def check_inbox(page):
    fixture = page.evaluate_handle("""async () => {
        const {mountInbox} = await import("./inbox.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.id = "inbox-test";
        const [left, right] = ["dark", "light"].map(mode => {
            const panel = host.appendChild(document.createElement("div"));
            panel.className = "gk";
            panel.dataset.mode = mode;
            return panel;
        });
        left.style.width = "320px";
        left.dir = "rtl";
        const items = Array.from("abcdef", key => Object.freeze({
            key, title:"PrivateTitle " + key, detail:"PrivateDetail " + key,
            time:"PrivateTime " + key, read:key === "b"
        }));
        const mount = options => mountInbox(left, {id:"team", items, pageSize:2, ...options});
        const first = mountInbox(left);
        const second = mountInbox(right);
        const identity = first.root.dataset.gpuiId;
        if (!identity || identity === second.root.dataset.gpuiId ||
            JSON.parse(first.root.dataset.gpuiState).page !== 0)
            throw Error("Expected distinct default scopes and an empty first page");
        if (mountInbox(left).root.dataset.gpuiId !== identity) throw Error("Remount changed scope");
        const a = mount();
        const b = mountInbox(right, {id:"personal", items, pageSize:2});
        const stale = a.root.querySelector("button[data-item=a]");
        return {host, left, mount, a, b, items, stale};
    }""")
    host = page.locator("#inbox-test")
    root = host.locator("[data-gpui-scope=team]")
    ids = {}

    def action(name):
        return root.locator(f"button[data-gpui-action={name}]")

    def toggle(key):
        return root.locator(f"button[data-gpui-action=toggle][data-item={key}]")

    def check(mode, number, pages, unread, keys, read=""):
        state, rows = root.evaluate("""root => [
            JSON.parse(root.dataset.gpuiState),
            [...root.querySelectorAll('button[data-gpui-action=toggle]')].map(el =>
                [el.dataset.item, el.getAttribute('aria-pressed')])
        ]""")
        assert state == dict(filter=mode, total=6, unread=unread, page=number, pages=pages), state
        assert rows == [[key, str(key in read).lower()] for key in keys], rows
        controls = host.evaluate("""host => {
            const result = [];
            for (const el of host.querySelectorAll("*")) {
                const d = el.dataset;
                if (Object.values(d).some(v => v.includes("Private")))
                    throw Error("inbox content in metadata");
                if (!el.matches("button")) continue;
                const state = JSON.parse(d.gpuiState);
                if (!d.gpuiId || !d.gpuiComponent || !JSON.parse(d.gpuiActions).includes(d.gpuiAction)
                    || state.disabled !== el.matches(":disabled,[aria-disabled=true]")
                    || (el.hasAttribute("aria-pressed") &&
                        state.pressed !== (el.getAttribute("aria-pressed") === "true")))
                    throw Error("incorrect control metadata for " + d.gpuiAction);
                result.push([el.closest("[data-gpui-scope]").dataset.gpuiScope,
                             d.gpuiAction, d.item, d.gpuiId]);
            }
            return result;
        }""")
        for scope, name, item, identifier in controls:
            assert ids.setdefault((scope, name, item), identifier) == identifier
        assert len(set(ids.values())) == len(ids)
        assert fixture.evaluate("f => f.left.scrollWidth <= f.left.clientWidth")

    try:
        assert fixture.evaluate("""({mount, items, left, a}) => {
            const invalid = [null, 0, -1, 1.5, NaN, Infinity, "2", 2 ** 53].map(pageSize => ({pageSize}));
            invalid.push({items:[...items, items[0]]}, {items:[{key:"a", title:" "}]});
            for (const options of invalid) {
                try { mount(options); return false; }
                catch { if (!left.contains(a.root)) return false; }
            }
            for (const attr of ["hidden", "inert"]) {
                left[attr] = true;
                a.root.querySelector("button[data-item=a]").click();
                if (JSON.parse(a.root.dataset.gpuiState).unread !== 5) return false;
                left[attr] = false;
            }
            return true;
        }""")
        check("all", 1, 3, 5, "ab", "b")
        expect(root).to_contain_text("PrivateTitle a")
        expect(action("prev")).to_be_disabled()
        action("next").press("Enter")
        check("all", 2, 3, 5, "cd")
        assert fixture.evaluate("""({stale, a}) => {
            if (stale.isConnected) return false;
            stale.click();
            a.root.append(stale);
            stale.click();
            stale.remove();
            return true;
        }""")
        action("prev").press("Space")
        # A discarded control must stay inert even at its former key and slot.
        fixture.evaluate("""({a, stale}) => {
            const current = a.root.querySelector("button[data-item=a]");
            current.before(stale);
            stale.click();
            stale.remove();
        }""")
        check("all", 1, 3, 5, "ab", "b")
        action("next").press("Enter")
        action("all").press("Space")
        check("all", 1, 3, 5, "ab", "b")
        action("next").press("Enter")
        action("unread").press("Space")
        check("unread", 1, 3, 5, "ac")
        action("next").press("Enter")
        action("next").press("Enter")
        check("unread", 3, 3, 5, "f")
        expect(action("next")).to_be_disabled()

        # Removing the last item can shrink the page, move back a page or empty the list.
        for key, number, remaining, keys in [
            ("f", 2, 4, "de"), ("e", 2, 3, "d"), ("d", 1, 2, "ac"),
            ("a", 1, 1, "c"), ("c", 0, 0, ""),
        ]:
            toggle(key).press("Space")
            expect(toggle(keys[0]) if keys else action("unread")).to_be_focused()
            check("unread", number, number, remaining, keys)
        expect(action("mark-all")).to_be_disabled()
        action("all").press("Enter")
        toggle("a").press("Enter")
        expect(toggle("a")).to_be_focused()
        check("all", 1, 3, 1, "ab", "b")

        assert fixture.evaluate("""f => {
            const old = f.a;
            const button = old.root.querySelector("button[data-item=a]");
            f.a = f.mount();
            old.destroy();
            button.click();
            return !old.root.isConnected && f.a.root.isConnected;
        }""")
        check("all", 1, 3, 5, "ab", "b")
        action("mark-all").press("Space")
        check("all", 1, 3, 0, "ab", "ab")
        action("next").press("Enter")
        check("all", 2, 3, 0, "cd", "cd")
        assert fixture.evaluate("""f => {
            f.a = f.mount();
            return f.left.querySelectorAll(".gk-inbox").length === 1;
        }""")
        action("unread").press("Enter")
        action("next").press("Enter")
        check("unread", 2, 3, 5, "de")
        action("mark-all").press("Space")
        expect(action("unread")).to_be_focused()
        check("unread", 0, 0, 0, "")
        expect(root.locator(".gk-inbox-empty")).to_be_visible()
        assert fixture.evaluate("""f => {
            f.a.destroy();
            f.a = f.mount({items:[]});
            const state = JSON.parse(f.a.root.dataset.gpuiState);
            return !f.a.root.querySelector("[data-item]") && state.page === 0 &&
                state.pages === 0 && state.total === 0 && state.unread === 0;
        }""")
        assert fixture.evaluate("""({a, b, left}) => {
            const next = a.root.querySelector("[data-gpui-action=next]");
            a.destroy();
            next.click();
            const other = JSON.parse(b.root.dataset.gpuiState);
            return !left.childElementCount && b.root.isConnected && other.page === 1 &&
                other.filter === "all" && other.unread === 5;
        }""")
    finally:
        fixture.evaluate("f => { f.a.destroy(); f.b.destroy(); f.host.remove(); }")
        fixture.dispose()
