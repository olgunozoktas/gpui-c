"""Standalone Chromium checks for the HTML app shell."""
import json

from playwright.sync_api import expect


def check_app_shell(page):
    fixture = page.evaluate_handle("""async () => {
        const {mountAppShell} = await import("./app-shell.js");
        const host = document.createElement("div");
        host.id = "shell-test";
        host.className = "gk";
        host.style.width = "600px";
        const items = [
            {key:"overview", label:"Home screen"},
            {key:"locked", label:"Unavailable", disabled:true},
            {key:"reports", label:"Monatsabrechnungsübersicht".repeat(4)}
        ];
        const events = [];
        const options = {title:"Workspace", items, active:"overview", onChange:k => events.push(k)};
        for (const invalid of [
            {items:[]}, {items:[items[0], items[0]]},
            {items:[items[0], {key:"", label:"Blank"}]},
            {items:[items[0], {key:"bad key", label:"Invalid"}]},
            {active:"missing"}, {active:"locked"}
        ]) {
            let rejected = false;
            try { mountAppShell(host, {...options, ...invalid}).destroy(); }
            catch { rejected = true; }
            if (!rejected || host.childElementCount) throw Error(JSON.stringify(invalid));
        }
        document.body.append(host);
        const a = mountAppShell(host, options);
        const b = mountAppShell(host, {items:items.slice(1), title:"Other"});
        a.main.appendChild(document.createElement("input"));
        const buttons = [...host.querySelectorAll("button")];
        return {host, a, b, events, buttons, mount:() => mountAppShell(host, options)};
    }""")
    host = page.locator("#shell-test")
    roots = host.locator('[data-gpui-scope="app-shell"]')
    root = roots.first
    toggle = root.locator('[data-gpui-part="toggle"]')
    heading = root.locator('[data-gpui-part="heading"]')
    destinations = root.locator('[data-gpui-part="destination"]')
    overview, locked, reports = (destinations.nth(i) for i in range(3))

    def state(node):
        return json.loads(node.get_attribute("data-gpui-state"))

    def resize(width):
        host.evaluate("(el, width) => el.style.width = width + 'px'", width)

    try:
        expect(roots).to_have_count(2)
        expect(root).to_have_attribute("data-gpui-component", "app-shell")
        assert state(root)["active"] == "overview" and not state(root)["compact"]
        expect(toggle).to_have_attribute("data-gpui-action", "toggle")
        expect(toggle).to_be_hidden()
        expect(overview).to_be_visible()
        expect(overview).to_have_accessible_name("Home screen")
        expect(overview).to_have_attribute("aria-current", "page")
        expect(locked).to_be_disabled()
        assert state(locked)["disabled"]
        locked.evaluate("el => el.dispatchEvent(new MouseEvent('click'))")
        expect(overview).to_have_attribute("data-gpui-action", "navigate")
        expect(roots.last.locator('[aria-current="page"]')).to_have_text("Monatsabrechnungsübersicht" * 4)
        ids = fixture.evaluate("""({buttons}) => buttons.map(({dataset:d}) => {
            if (!d.gpuiComponent || !d.gpuiId || !JSON.parse(d.gpuiActions).includes(d.gpuiAction))
                throw Error("Missing control metadata");
            return d.gpuiId;
        })""")
        assert len(ids) == len(set(ids)) == 7
        assert fixture.evaluate("""({a, events}) => a.select("missing") === false &&
            a.select("locked") === false && !events.length && a.select("reports") === true""")
        expect(reports).to_have_attribute("aria-current", "page")
        assert state(reports)["current"] == "page" and not state(overview).get("current")
        reports.focus()
        resize(599)
        expect(toggle).to_be_focused()
        expect(reports).to_be_hidden()
        overview.evaluate("el => el.click()")
        assert state(root)["active"] == "reports" and state(root)["compact"]
        resize(600)
        expect(reports).to_be_focused()
        overview.press("Enter")
        expect(heading).to_have_text("Home screen")
        assert fixture.evaluate("f => f.events") == ["reports", "overview"]

        resize(320)
        expect(toggle).to_be_visible()
        for mode, direction in (("light", "ltr"), ("dark", "rtl")):
            host.evaluate("(el, [mode, dir]) => {el.dataset.mode = mode; el.dir = dir}", [mode, direction])
            toggle.press("Enter")
            expect(toggle).to_have_attribute("aria-expanded", "true")
            assert state(toggle)["expanded"]
            expect(overview).to_be_visible()
            expect(roots.last.locator('[data-gpui-part="destination"]').first).to_be_hidden()
            assert root.evaluate("""el => [el, ...el.querySelectorAll("button")].every(n =>
                n.scrollWidth <= n.clientWidth + 1 && (n === el || n.offsetHeight >= 44))""")
            expect(toggle).to_be_focused()
            page.keyboard.press("Tab")
            expect(overview).to_be_focused()
            page.keyboard.press("Tab")
            expect(reports).to_be_focused()
            assert reports.evaluate("el => parseFloat(getComputedStyle(el).outlineWidth) > 0")
            page.keyboard.press("Escape")
            expect(toggle).to_be_focused()
            expect(overview).to_be_hidden()
            assert not state(toggle)["expanded"]

        toggle.click()
        reports.click()
        expect(heading).to_be_focused()
        expect(heading).to_have_text("Monatsabrechnungsübersicht" * 4)
        expect(reports).to_be_hidden()
        assert root.evaluate("el => el.scrollWidth <= el.clientWidth")
        nested = root.locator("input:not([type])")
        nested.fill("sample draft")
        assert nested.get_attribute("data-gpui-id") is None
        assert fixture.evaluate("""({a,b}) => [a,b].every(shell => {
            const field = document.createElement("input");
            field.type = "number";
            field.value = "123456";
            shell.main.append(field);
            field.dispatchEvent(new Event("input", {bubbles:true}));
            return !field.dataset.gpuiState;
        })""")
        expect(host.locator('input[type="number"][data-gpui-state]')).to_have_count(0)
        resize(600)
        expect(reports).to_be_visible()
        expect(nested).to_be_focused()
        expect(nested).to_have_value("sample draft")
        assert fixture.evaluate("""({host, buttons}) => buttons.every(b => host.contains(b)) &&
            [...host.querySelectorAll("[data-gpui-state]")].every(n =>
                !/sample draft|Monatsabrechnung|Home screen|Unavailable|Workspace/i.test(
                    n.dataset.gpuiId + n.dataset.gpuiState))""")
        assert host.locator("button").evaluate_all("els => els.map(el => el.dataset.gpuiId)") == ids
        assert fixture.evaluate("""({host,a,b,mount,events}) => {
            const stale = a.root.querySelector('[data-gpui-part="destination"]');
            stale.remove();
            stale.click();
            if (a.select("overview") || events.length !== 3) return false;
            a.destroy();
            b.destroy();
            if (host.childElementCount) return false;
            const next = mount();
            stale.click();
            const clean = !a.select("overview") &&
                next.root.querySelector('[aria-current="page"]').textContent === "Home screen" &&
                events.join() === "reports,overview,reports";
            next.destroy();
            return clean && !host.childElementCount;
        }""")
    finally:
        fixture.evaluate("({host,a,b}) => {a.destroy(); b.destroy(); host.remove()}")
        fixture.dispose()
