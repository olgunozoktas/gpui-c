"""Direct navigation and end-of-list controls in the standalone Projects API."""
from uuid import uuid4

from playwright.sync_api import expect


def check_project_jump(page):
    fixture = page.evaluate_handle("""async () => {
        const {mountProjects} = await import("./projects.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.id = "project-jump-test";
        host.className = "gk";
        host.dataset.mode = "dark";
        host.style.width = "262px";
        host.dir = "rtl";
        const projects = Array.from({length:1000}, (_, i) => ({
            key:"p-" + i, name:"Example " + i, status:i ? "active" : "paused"
        }));
        const mount = () => mountProjects(host, {id:"jump-test", projects, pageSize:12, onOpen() {}});
        return {host, mount, api:mount()};
    }""")
    root = page.locator('#project-jump-test [data-gpui-scope="jump-test"]')
    field = root.locator('input[type="text"][inputmode="numeric"]')
    jump = root.locator('button[data-gpui-action="jump"]')
    back = root.locator('button[data-gpui-action="previous-end"]')
    forward = root.locator('button[data-gpui-action="next-end"]')
    first = root.locator('button[data-gpui-action="open"]').first
    search = root.locator('input[type="search"]')
    controls = (field, jump, back, forward)

    def check(number, pages=84):
        assert root.get_attribute("data-page") == str(number)
        assert root.get_attribute("data-pages") == str(pages)
        assert field.is_disabled() == jump.is_disabled() == (pages < 2)
        if pages > 1:
            expect(field).to_have_value(str(number))
            expect(root.get_by_role("navigation", name="End of project list")).to_contain_text(
                f"Page {number} of {pages}"
            )
            expect(back).to_be_visible()
            expect(forward).to_be_visible()
        else:
            expect(back).to_be_hidden()
            expect(forward).to_be_hidden()
        for control, identifier in zip(controls, ids):
            assert control.get_attribute("data-gpui-id") == identifier
            assert control.get_attribute("data-page") == str(number)
            assert control.get_attribute("data-pages") == str(pages)
            assert control.evaluate("""el => {
                const d = el.dataset, state = JSON.parse(d.gpuiState);
                return JSON.parse(d.gpuiActions).includes(d.gpuiAction) &&
                    state.disabled === el.disabled && !state.invalid && !("value" in state);
            }""")
        assert back.is_disabled() == (number <= 1)
        assert forward.is_disabled() == (number >= pages)

    try:
        expect(field).to_have_accessible_name("Page number")
        expect(jump).to_have_accessible_name("Go to page")
        expect(back).to_have_accessible_name("Previous projects")
        expect(forward).to_have_accessible_name("Next projects")
        ids = [control.get_attribute("data-gpui-id") for control in controls]
        assert all(ids) and len(set(ids)) == len(ids)
        assert root.evaluate("""root => {
            const controls = [...root.querySelectorAll("button,input,select")];
            const ids = controls.map(el => el.dataset.gpuiId);
            const list = root.querySelector("ul");
            const after = el => list.compareDocumentPosition(el) & Node.DOCUMENT_POSITION_FOLLOWING;
            return new Set(ids).size === ids.length && controls.every(el =>
                el.dataset.gpuiAction.endsWith("-end") ? after(el) : true);
        }""")
        check(1)
        root.get_by_role("button", name="List", exact=True).click()
        root.evaluate("el => el.style.fontSize = '28.8px'")
        expect(root.locator("nav:last-child span")).to_be_visible()
        assert abs(back.bounding_box()["y"] - forward.bounding_box()["y"]) < 1
        expect(root.locator("nav div span")).to_be_visible()
        assert root.evaluate("el => el.scrollWidth <= el.clientWidth")
        root.evaluate("el => el.style.removeProperty('font-size')")
        root.get_by_role("button", name="Grid", exact=True).click()
        field.press("Tab")
        expect(jump).to_be_focused()
        jump.press("Shift+Tab")
        expect(field).to_be_focused()
        field.fill("84")
        assert root.get_attribute("data-page") == "1"
        field.press("Enter")
        expect(first).to_be_focused()
        check(84)
        expect(root.locator("li[data-project]")).to_have_count(4)
        expect(first).to_have_accessible_name("Example 996")
        back.press("Space")
        expect(first).to_be_focused()
        check(83)
        back.press("Tab")
        expect(forward).to_be_focused()
        forward.press("Shift+Tab")
        expect(back).to_be_focused()
        forward.press("Enter")
        expect(first).to_be_focused()
        check(84)

        token = str(uuid4().int)
        for draft in ("", "0", "85", "2.5", "2e1", "+2", "-2", " 2", "2 ", "2x", token):
            field.fill(draft)
            if draft == token:
                jump.click()
            else:
                field.press("Enter")
            expect(field).to_be_focused()
            assert field.evaluate("(el, draft) => el.value === draft", draft)
            assert root.get_attribute("data-page") == "84"
            assert field.evaluate("""el => {
                const id = el.getAttribute("aria-errormessage") || el.getAttribute("aria-describedby");
                return el.getAttribute("aria-invalid") === "true" &&
                    JSON.parse(el.dataset.gpuiState).invalid === true &&
                    id?.split(/ +/).some(key => {
                        const error = document.getElementById(key);
                        return error?.getClientRects().length && error.textContent.includes("84");
                    });
            }""")
        assert fixture.evaluate("""({host}, token) =>
            [host.outerHTML, location.href, JSON.stringify(sessionStorage), JSON.stringify(localStorage)]
                .every(text => !text.toLowerCase().includes(token))""", token)
        field.press("Escape")
        expect(field).to_be_focused()
        check(84)
        field.fill("0")
        jump.click()
        expect(field).to_be_focused()
        field.fill("2")
        jump.click()
        expect(first).to_be_focused()
        check(2)
        expect(first).to_have_accessible_name("Example 12")

        # Check state before the agent's MutationObserver can repair stale metadata.
        assert root.evaluate("""root => {
            const field = root.querySelector('input[inputmode="numeric"]');
            const jump = root.querySelector('[data-gpui-action="jump"]');
            field.value = "1";
            jump.click();
            const controls = root.querySelectorAll("[data-page]");
            return root.dataset.page === "1" && [...controls].every(el =>
                el.dataset.page === "1" && JSON.parse(el.dataset.gpuiState).disabled === el.disabled);
        }""")
        check(1)
        assert fixture.evaluate("""({host, api:{root}}) => {
            const field = root.querySelector('input[inputmode="numeric"]');
            const jump = root.querySelector('[data-gpui-action="jump"]');
            const next = root.querySelector('[data-gpui-action="next-end"]');
            const enter = () => field.dispatchEvent(new KeyboardEvent("keydown", {key:"Enter", bubbles:true}));
            field.value = "3";
            for (const attr of ["hidden", "inert"]) {
                host[attr] = true;
                jump.click();
                enter();
                next.click();
                host[attr] = false;
                if (root.dataset.page !== "1") return false;
            }
            for (const el of [field, jump, next]) {
                const parent = el.parentNode, sibling = el.nextSibling;
                el.remove();
                if (el === field) enter();
                else el.click();
                parent.insertBefore(el, sibling);
                if (root.dataset.page !== "1") return false;
            }
            return true;
        }""")
        search.fill("Example 999")
        check(1, 1)
        search.fill("absent")
        check(0, 0)
        root.get_by_role("button", name="Reset filters").press("Enter")
        check(1)
        assert fixture.evaluate("""f => {
            const old = f.api;
            const field = old.root.querySelector('input[inputmode="numeric"]');
            field.value = "7";
            f.api = f.mount();
            old.destroy();
            if (field.isConnected || field.value) return false;
            field.value = "2";
            field.dispatchEvent(new KeyboardEvent("keydown", {key:"Enter", bubbles:true}));
            old.root.querySelector('[data-gpui-action="jump"]').click();
            old.root.querySelector('[data-gpui-action="next-end"]').click();
            return old.root.dataset.page === "1";
        }""")
        check(1)
    finally:
        fixture.evaluate("f => { f.api.destroy(); f.host.remove(); }")
        fixture.dispose()
