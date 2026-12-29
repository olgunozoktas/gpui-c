"""Exercise optional paging through the standalone Projects API."""
from uuid import uuid4

from playwright.sync_api import expect

from check_projects import pressed, state


def check_project_pages(page):
    fixture = page.evaluate_handle("""async () => {
        const {mountProjects} = await import("./projects.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.id = "project-pages-test";
        const [left, right] = ["dark", "light"].map(mode => {
            const panel = host.appendChild(document.createElement("div"));
            panel.className = "gk";
            panel.dataset.mode = mode;
            return panel;
        });
        left.style.width = "320px";
        left.dir = "rtl";
        const projects = ["Delta lab", "Echo", "Charlie lab", "Alpha", "Bravo lab"]
            .map((name, i) => ({key:"p-" + i, name, status:i === 1 ? "paused" : "active"}));
        const opened = [];
        const mount = pageSize => mountProjects(left, {
            id:"paged", projects, pageSize, onOpen:key => opened.push(key)
        });
        const a = mount(2);
        const b = mountProjects(right, {id:"single", projects, pageSize:1, onOpen() {}});
        const stale = [...left.querySelectorAll("li button")];
        return {host, left, right, a, b, mount, mountProjects, opened, stale};
    }""")
    host = page.locator("#project-pages-test")
    root = host.locator('[data-gpui-scope="paged"]')
    other = host.locator('[data-gpui-scope="single"]')
    previous = root.locator('button[data-gpui-action="previous"]')
    forward = root.locator('button[data-gpui-action="next"]')
    first = root.locator('button[data-gpui-action="open"]').first
    pin = root.locator('[data-project="p-4"] button[data-gpui-action="pin"]')
    search = root.locator("input[type=search]")
    status = root.get_by_label("Project status")
    sort = root.get_by_label("Sort projects")
    ids = {}
    pager_ids = [button.get_attribute("data-gpui-id") for button in (previous, forward)]

    def check(number, pages, keys):
        assert root.get_attribute("data-page") == str(number)
        assert root.get_attribute("data-pages") == str(pages)
        assert root.locator("li[data-project]").evaluate_all(
            "rows => rows.map(el => el.dataset.project)"
        ) == ["p-" + str(i) for i in keys]
        if pages:
            expect(root.get_by_role("status")).to_contain_text(f"Page {number} of {pages}")
        for button, identifier, disabled in zip((previous, forward), pager_ids, (number <= 1, number >= pages)):
            assert button.get_attribute("data-gpui-id") == identifier
            assert button.get_attribute("data-page") == str(number)
            assert button.get_attribute("data-pages") == str(pages)
            assert button.is_disabled() == disabled == state(button)["disabled"]
        controls = root.locator("button[data-gpui-action]").evaluate_all("""buttons =>
            buttons.map(({dataset:d}) => [d.gpuiId, d.gpuiAction, JSON.parse(d.gpuiActions)])""")
        assert len(set(control[0] for control in controls)) == len(controls)
        for identifier, action, actions in controls:
            assert identifier and action in actions
        for key in keys:
            row = root.locator(f'[data-project="p-{key}"]')
            expect(row).to_be_visible()
            pair = row.locator("button").evaluate_all("els => els.map(el => el.dataset.gpuiId)")
            assert len(pair) == 2 and pair == ids.setdefault(key, pair)

    try:
        check(1, 3, [0, 1])
        expect(previous).to_have_accessible_name("Previous page")
        expect(forward).to_have_accessible_name("Next page")
        expect(root.get_by_role("status")).to_contain_text("5 projects")
        assert fixture.evaluate("""({mount, left, a}) => {
            for (const size of [0, -1, 1.5, "2", true, null, NaN, Infinity, 2 ** 53]) {
                try { mount(size); return false; }
                catch { if (left.firstChild !== a.root) return false; }
            }
            return true;
        }""")
        assert fixture.evaluate("""({left}) => {
            const next = left.querySelector('[data-gpui-action="next"]');
            for (const attr of ["hidden", "inert"]) {
                left[attr] = true;
                next.click();
                left[attr] = false;
            }
            const parent = next.parentElement;
            const sibling = next.nextSibling;
            next.remove();
            next.click();
            parent.insertBefore(next, sibling);
            return left.scrollWidth <= left.clientWidth;
        }""")
        check(1, 3, [0, 1])
        forward.press("Enter")
        expect(first).to_be_focused()
        check(2, 3, [2, 3])
        assert fixture.evaluate("""({stale, opened}) => {
            for (const button of stale) button.click();
            return !opened.length && stale.every(button => !button.isConnected);
        }""")
        previous.press("Tab")
        expect(forward).to_be_focused()
        forward.press("Shift+Tab")
        expect(previous).to_be_focused()
        forward.press("Space")
        check(3, 3, [4])
        expect(first).to_be_focused()
        first.press("Enter")
        assert fixture.evaluate("f => f.opened") == ["p-4"]
        saved = pin.element_handle()
        for key, value in (("Enter", True), ("Space", False)):
            pin.press(key)
            assert saved.evaluate("button => button === document.activeElement")
            pressed(pin, value)
            if value:
                check(1, 3, [4, 0])
            else:
                check(3, 3, [4])
        saved.dispose()
        previous.press("Enter")
        expect(first).to_be_focused()
        check(2, 3, [2, 3])
        root.get_by_role("button", name="List", exact=True).press("Space")
        check(2, 3, [2, 3])
        sort.select_option("name")
        check(1, 3, [3, 4])
        forward.click()
        status.select_option("active")
        check(1, 2, [3, 4])
        forward.click()
        check(2, 2, [2, 0])
        search.fill("LAB")
        check(1, 2, [4, 2])
        forward.click()
        check(2, 2, [0])
        filtered_pin = root.locator('[data-project="p-0"] button[data-gpui-action="pin"]')
        filtered_pin.press("Space")
        check(1, 2, [0, 4])
        expect(filtered_pin).to_be_focused()
        filtered_pin.press("Enter")
        check(2, 2, [0])
        expect(filtered_pin).to_be_focused()
        token = uuid4().hex
        search.fill(token)
        check(0, 0, [])
        assert fixture.evaluate("""({host}, token) =>
            [host.outerHTML, location.href, JSON.stringify(sessionStorage), JSON.stringify(localStorage)]
                .every(text => !text.toLowerCase().includes(token))""", token)
        root.get_by_role("button", name="Reset filters").press("Enter")
        expect(search).to_be_focused()
        expect(search).to_have_value("")
        expect(status).to_have_value("all")
        check(1, 3, [3, 4])
        sort.select_option("recent")
        check(1, 3, [0, 1])
        # Inspect during the same turn, before MutationObserver can fill missing metadata.
        assert other.evaluate("""root => {
            const next = root.querySelector('[data-gpui-action="next"]');
            const prev = root.querySelector('[data-gpui-action="previous"]');
            const state = el => JSON.parse(el.dataset.gpuiState);
            for (let page = 2; page <= 5; ++page) {
                next.click();
                if (root.dataset.page !== String(page) || state(prev).disabled ||
                    state(next).disabled !== (page === 5)) return false;
                const open = root.querySelector('[data-gpui-action="open"]');
                if (document.activeElement !== open || state(open).disabled !== false) return false;
            }
            return next.disabled && root.querySelectorAll("li").length === 1;
        }""")
        check(1, 3, [0, 1])
        expect(other).to_have_attribute("data-page", "5")
        expect(other).to_have_attribute("data-pages", "5")
        expect(other.locator("li[data-project]")).to_have_count(1)
        assert fixture.evaluate("""f => {
            const stale = f.a;
            const next = f.left.querySelector('[data-gpui-action="next"]');
            f.a = f.mount(2);
            stale.destroy();
            next.click();
            return !next.isConnected && stale.root.dataset.page === "1";
        }""")
        check(1, 3, [0, 1])
        assert fixture.evaluate("""f => {
            f.a = f.mount(Number.MAX_SAFE_INTEGER);
            if (f.a.root.querySelectorAll("li[data-project]").length !== 5) return false;
            f.a = f.mountProjects(f.left, {id:"paged", projects:[], pageSize:2, onOpen() {}});
            return f.a.root.dataset.page === "0" && f.a.root.dataset.pages === "0";
        }""")
    finally:
        fixture.evaluate("f => { f.a.destroy(); f.b.destroy(); f.host.remove(); }")
        fixture.dispose()
