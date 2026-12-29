"""Exercise the standalone project browser independently of the studio routes."""
import json
import re
from uuid import uuid4

from playwright.sync_api import expect


def state(node):
    return json.loads(node.get_attribute("data-gpui-state"))


def pressed(node, value):
    expect(node).to_have_attribute("aria-pressed", str(value).lower())
    assert state(node)["pressed"] is value


def check_projects(page):
    token = uuid4().hex
    leaks = []

    def request(req):
        if (req.resource_type in ("document", "fetch", "xhr", "ping") or
                token in req.url.lower() or token.encode() in (req.post_data_buffer or b"").lower()):
            leaks.append(req.resource_type)

    def console(msg):
        if token in msg.text.lower():
            leaks.append(msg.type)

    page.on("request", request)
    page.on("console", console)
    try:
        check_mounts(page, token)
        assert not leaks and token not in page.url.lower()
    finally:
        page.remove_listener("request", request)
        page.remove_listener("console", console)


def check_mounts(page, token):
    fixture = page.evaluate_handle("""async () => {
        const {mountProjects} = await import("./projects.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.id = "projects-test";
        const [left, right, empty] = ["dark", "light", "light"].map(mode => {
            const node = host.appendChild(document.createElement("div"));
            node.className = "gk";
            node.dataset.mode = mode;
            return node;
        });
        left.dir = "rtl";
        left.style.width = "320px";
        const projects = Object.freeze([
            {key:"first", name:"Cedar lab", status:"active"},
            {key:"second", name:"Zinc lab", status:"paused", pinned:true},
            {key:"third", name:"Amber", status:"complete"},
            {key:"last", name:"Birch <em>lab</em>", status:"active"}
        ].map(Object.freeze));
        const opened = [];
        const mount = () => mountProjects(left, {
            id:"test-left", projects, onOpen:key => opened.push(key)
        });
        const a = mount();
        const b = mountProjects(right, {id:"test-right", projects, onOpen:() => {}});
        const c = mountProjects(empty, {id:"test-empty", projects:[], onOpen:() => {}});
        const saved = [...left.querySelectorAll("li[data-project]")].map(row => ({
            row, buttons:[...row.querySelectorAll("button")].map(el => [el, el.dataset.gpuiId])
        }));
        return {host, left, projects, mountProjects, mount, a, b, c, saved, opened};
    }""")
    host = page.locator("#projects-test")
    left, right, empty = [host.locator(":scope > div").nth(i) for i in range(3)]
    rows = "li[data-project]"
    search = left.locator("input")
    status = left.locator('select:has(option[value="active"])')
    sort = left.locator('select:has(option[value="recent"])')
    grid = left.get_by_role("button", name=re.compile(r"\bgrid\b", re.I))
    listing = left.get_by_role("button", name=re.compile(r"\blist\b", re.I))
    reset = left.get_by_role("button", name="Reset filters")
    last = left.locator('li[data-project="last"]')
    pin = last.locator('button[data-gpui-action="pin"]')
    launch = last.locator('button[data-gpui-action="open"]')
    initial = ["second", "first", "third", "last"]

    def order(keys, root=left):
        assert root.locator(rows).evaluate_all(
            "els => els.filter(el => el.getClientRects().length).map(el => el.dataset.project)"
        ) == keys

    def retained():
        assert fixture.evaluate("""({left, saved}) => saved.length === 4 &&
            saved.every(({row, buttons}) => left.contains(row) && buttons.length === 2 &&
                buttons.every(([el,id]) => row.contains(el) && id && el.dataset.gpuiId === id))""")

    def private():
        assert fixture.evaluate("""({host}, token) =>
            [host.outerHTML, JSON.stringify(localStorage), JSON.stringify(sessionStorage)]
                .every(text => !text.toLowerCase().includes(token))""", token)

    try:
        order(initial)
        order(initial, right)
        order([], empty)
        expect(empty.get_by_role("status")).to_contain_text("No projects")
        expect(last).to_contain_text("Birch <em>lab</em>")
        expect(last.locator("em")).to_have_count(0)
        retained()
        ids = []
        for node in host.locator("input, select, button").all():
            if node.is_visible():
                expect(node).to_have_accessible_name(re.compile(r"\S"))
            action = node.get_attribute("data-gpui-action")
            assert action and action in json.loads(node.get_attribute("data-gpui-actions"))
            assert state(node)["disabled"] == node.is_disabled()
            ids.append(node.get_attribute("data-gpui-id"))
        assert all(ids) and len(set(ids)) == len(ids)
        assert not re.search("cedar|zinc|amber|birch", " ".join(ids), re.I)
        assert fixture.evaluate("""({mountProjects, projects}) => {
            const sample = projects[0];
            function rejected(id, items) {
                const target = document.createElement("div");
                try {
                    mountProjects(target, {id, projects:items, onOpen:() => {}}).destroy();
                    return false;
                } catch { return !target.childElementCount; }
            }
            for (const key of ["", "9", "A", "has space", "a.b", "a".repeat(49)]) {
                if (!rejected(key, projects) || !rejected("valid", [{...sample,key}])) return false;
            }
            return rejected("valid", [sample,sample]) &&
                rejected("valid", [{...sample,status:"unknown"}]);
        }""")
        expect(status).to_have_value("all")
        expect(sort).to_have_value("recent")
        search.press("Tab")
        expect(status).to_be_focused()
        status.press("Shift+Tab")
        expect(search).to_be_focused()
        pressed(grid, True)
        pressed(listing, False)
        listing.press("Space")
        expect(listing).to_be_focused()
        pressed(listing, True)
        pressed(grid, False)
        sort.select_option("name")
        assert state(sort)["index"] == sort.evaluate("el => el.selectedIndex")
        order(["second", "third", "last", "first"])
        pressed(pin, False)
        pin.press("Enter")
        expect(pin).to_be_focused()
        pressed(pin, True)
        order(["last", "second", "third", "first"])
        retained()
        order(initial, right)
        pin.press("Space")
        pressed(pin, False)
        launch.press("Enter")
        assert fixture.evaluate("f => f.opened") == ["last"]
        search.fill("LAB")
        assert state(search)["filled"]
        order(["second", "last", "first"])
        for value, keys in (("active", ["last", "first"]), ("paused", ["second"]), ("complete", [])):
            status.select_option(value)
            assert state(status)["index"] == status.evaluate("el => el.selectedIndex")
            order(keys)
        expect(reset).to_be_visible()
        expect(left.get_by_role("status")).to_contain_text("No matching projects")
        fixture.evaluate("""({saved}) => {
            for (const {buttons} of saved) for (const [el] of buttons) el.click();
        }""")
        assert fixture.evaluate("f => f.opened") == ["last"]
        reset.press("Enter")
        expect(search).to_be_focused()
        expect(search).to_have_value("")
        assert not state(search)["filled"]
        expect(status).to_have_value("all")
        sort.select_option("recent")
        grid.press("Enter")
        order(initial)
        retained()
        for width in (320, 720, 1160):
            assert left.evaluate("""(el, width) => {
                el.style.width = width + "px";
                return el.scrollWidth <= el.clientWidth;
            }""", width)
            expect(grid).to_be_focused()
        assert fixture.evaluate("""({left, opened}) => {
            const open = left.querySelector('button[data-gpui-action="open"]');
            for (const attr of ["hidden","inert"]) {
                left[attr] = true;
                open.click();
                left[attr] = false;
            }
            return opened.length === 1;
        }""")
        search.fill(token)
        order([])
        private()
        assert fixture.evaluate("""f => {
            const input = f.left.querySelector("input");
            f.a.destroy();
            if (input.value || input.isConnected) return false;
            f.a = f.mount();
            const stale = f.a;
            const open = f.left.querySelector('button[data-gpui-action="open"]');
            f.a = f.mount();
            stale.destroy();
            open.click();
            return !open.isConnected && f.opened.length === 1;
        }""")
        expect(search).to_have_value("")
        order(initial)
        order(initial, right)
        private()
    finally:
        fixture.evaluate("f => { f.a.destroy(); f.b.destroy(); f.c.destroy(); f.host.remove(); }")
        fixture.dispose()
