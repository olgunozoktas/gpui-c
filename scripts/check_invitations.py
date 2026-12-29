"""Exercise standalone invitation editors without using the gallery's instance."""
import json
import re
from uuid import uuid4

from playwright.sync_api import expect


def part(parent, key):
    return parent.locator(f'[data-gpui-part="{key}"]')


def state(node):
    return json.loads(node.get_attribute("data-gpui-state"))


def check_phase(form, phase, count):
    data = state(form)
    assert data["phase"] == phase and data["count"] == count
    expect(part(form, "row")).to_have_count(count)


def control_ids(root):
    controls = root.locator("input, select, button")
    ids = []
    for node in controls.all():
        expect(node).to_have_accessible_name(re.compile(r"\S"))
        action = node.get_attribute("data-gpui-action")
        assert action and action in json.loads(node.get_attribute("data-gpui-actions"))
        assert state(node)["disabled"] == node.is_disabled()
        ids.append(node.get_attribute("data-gpui-id"))
    assert ids and all(ids) and len(set(ids)) == len(ids)
    return ids


def linked_error(field):
    expect(field).to_have_attribute("aria-invalid", "true")
    assert state(field)["invalid"]
    message = field.evaluate(r"""el => {
        const ids = ["aria-describedby", "aria-errormessage"]
            .flatMap(key => (el.getAttribute(key) || "").split(/\s+/));
        const row = el.closest('[data-gpui-part="row"]');
        return ids.map(id => document.getElementById(id))
            .filter(node => node && row.contains(node) && node.getClientRects().length)
            .map(node => node.innerText.trim()).join("");
    }""")
    assert message
    return message


def check_invitations(page):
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
        const {mountInvitations} = await import("./invitations.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.id = "invitations-test";
        const [left, right] = ["dark", "light"].map(mode => {
            const node = host.appendChild(document.createElement("div"));
            node.className = "gk";
            node.dataset.mode = mode;
            return node;
        });
        left.dir = "rtl";
        left.style.width = "300px";
        const mount = () => mountInvitations(left);
        return {host, left, mount, a:mount(), b:mountInvitations(right)};
    }""")
    forms = page.locator('#invitations-test form[data-gpui-scope="invitations"]')
    form, other = forms.first, forms.last
    rows, emails, roles, remove, add, preview, reset = (
        part(form, key) for key in ("row", "email", "role", "remove", "add", "preview", "reset")
    )
    first, second, third = (emails.nth(i) for i in range(3))
    addresses = [f"{token}{n}@example.invalid" for n in range(3)]

    def private():
        assert fixture.evaluate("""({host}, token) =>
            [host.outerHTML, JSON.stringify(localStorage), JSON.stringify(sessionStorage)]
                .every(text => !text.toLowerCase().includes(token))""", token)

    try:
        expect(forms).to_have_count(2)
        check_phase(form, "editing", 1)
        expect(remove).to_be_disabled()
        expect(first).to_have_value("")
        expect(roles).to_have_value("viewer")
        ids = [node.get_attribute("data-gpui-id") for node in forms.all()]
        ids += control_ids(form) + control_ids(other)
        assert all(ids) and len(set(ids)) == len(ids)
        assert fixture.evaluate("""({left,a}) => {
            const add = a.root.querySelector('[data-gpui-part="add"]');
            for (const key of ["hidden","inert"]) {
                left[key] = true;
                add.click();
                left[key] = false;
            }
            return a.root.querySelectorAll("input").length === 1;
        }""")
        assert fixture.evaluate("""({a}) => {
            let ready = false;
            a.root.addEventListener("focusin", e => {
                ready = !!e.target.dataset.gpuiState && !!e.target.dataset.gpuiActions;
            }, {once:true});
            a.root.querySelector('[data-gpui-part="add"]').click();
            a.root.reset();
            return ready;
        }""")
        # Read inside the event stack, before MutationObserver callbacks.
        assert fixture.evaluate("""({a:{root}}) => {
            const field = root.querySelector("input");
            const invalid = node => JSON.parse(node.dataset.gpuiState).invalid === true;
            let focused = false;
            root.querySelector('[data-gpui-part="preview"]').focus();
            field.addEventListener("focus", () => { focused = invalid(field); }, {once:true});
            root.requestSubmit();
            if (!focused || !invalid(field)) return false;
            field.value = "one@example.invalid";
            field.dispatchEvent(new Event("input", {bubbles:true}));
            if (invalid(field)) return false;
            root.querySelector('[data-gpui-part="add"]').click();
            const duplicate = root.querySelectorAll("input")[1];
            duplicate.value = field.value;
            root.requestSubmit();
            if (!invalid(duplicate)) return false;
            const select = root.querySelector("select");
            select.selectedIndex = 1;
            for (const type of ["input", "change"])
                select.dispatchEvent(new Event(type, {bubbles:true}));
            if (!invalid(duplicate) || JSON.parse(select.dataset.gpuiState).index !== 1 ||
                JSON.parse(root.dataset.gpuiState).phase !== "invalid") return false;
            root.querySelector('[data-gpui-part="remove"]').click();
            const promoted = !invalid(duplicate) && !duplicate.hasAttribute("aria-describedby");
            root.reset();
            const add = root.querySelector('[data-gpui-part="add"]');
            add.click();
            add.click();
            root.querySelectorAll('[data-gpui-part="remove"]')[2].click();
            const survivors = [...root.querySelectorAll('[data-gpui-part="remove"]')];
            const correct = survivors.length === 2 && survivors.every((button, i) =>
                !button.disabled && button.getAttribute("aria-label") === "Remove recipient " + (i + 1));
            root.reset();
            return promoted && correct;
        }"""), "Invitation error state must agree with ARIA before focus and event return"
        original = control_ids(rows.first)
        preview.press("Enter")
        check_phase(form, "invalid", 1)
        expect(first).to_be_focused()
        missing = linked_error(first)
        first.fill(token)
        first.press("Enter")
        expect(first).to_be_focused()
        assert linked_error(first) != missing
        first.fill(addresses[0])
        first.press("Tab")
        expect(roles).to_be_focused()
        for i in (1, 2):
            add.press("Space")
            check_phase(form, "editing", i + 1)
            expect(emails.nth(i)).to_be_focused()
            emails.nth(i).fill(addresses[0].upper())
        roles.last.select_option("editor")
        assert control_ids(rows.first) == original
        expanded = control_ids(form)
        assert state(roles.last)["index"] == roles.last.evaluate("el => el.selectedIndex")
        assert all(state(email)["filled"] for email in emails.all())
        preview.press("Enter")
        check_phase(form, "invalid", 3)
        expect(second).to_be_focused()
        expect(first).not_to_have_attribute("aria-invalid", "true")
        linked_error(second)
        linked_error(third)
        private()
        second.fill(addresses[1])
        preview.click()
        expect(third).to_be_focused()
        third.fill(addresses[2])
        preview.press("Enter")
        check_phase(form, "preview", 3)
        expect(form.get_by_role("status")).to_contain_text(re.compile(r"\b3\b"))
        assert control_ids(form) == expanded
        expect(form.locator('[aria-invalid="true"]')).to_have_count(0)
        private()

        roles.first.select_option("editor")
        check_phase(form, "editing", 3)
        # Keep references to the original nodes to distinguish keyed updates from rebuilding.
        survivors = [control_ids(row) for row in (rows.first, rows.last)]
        fixture.evaluate("""f => {
            const rows = f.a.root.querySelectorAll('[data-gpui-part="row"]');
            f.kept = [rows[0], rows[2]].flatMap(row => [...row.querySelectorAll("input,select,button")]);
            f.deletedEmail = rows[1].querySelector("input");
            f.removed = rows[1].querySelector('[data-gpui-part="remove"]');
            f.a.root.querySelector("button[data-gpui-part=add]").textContent = "Einladungsadresse".repeat(6);
        }""")
        third.focus()
        for width in (300, 479, 480, 599, 600):
            assert fixture.evaluate("""({left}, width) => {
                left.style.width = width + "px";
                return getComputedStyle(left.firstElementChild).direction === "rtl" &&
                    left.scrollWidth <= left.clientWidth;
            }""", width)
            stacked = rows.first.evaluate("""row =>
                row.querySelector("select").getBoundingClientRect().top >=
                row.querySelector("input").getBoundingClientRect().bottom""")
            assert stacked == (width < 480)
            expect(third).to_be_focused()
        remove.nth(1).press("Enter")
        check_phase(form, "editing", 2)
        expect(second).to_be_focused()
        fixture.evaluate("f => f.removed.click()")
        assert fixture.evaluate("f => !f.deletedEmail.value && !f.removed.isConnected && f.kept.every(el => f.a.root.contains(el))")
        assert [control_ids(row) for row in rows.all()] == survivors
        assert first.input_value() == addresses[0] and second.input_value() == addresses[2]
        expect(roles.last).to_have_value("editor")
        remove.last.press("Space")
        expect(first).to_be_focused()
        expect(remove).to_be_disabled()
        assert state(remove)["disabled"]
        check_phase(other, "editing", 1)
        expect(part(other, "email")).to_have_value("")
        part(other, "email").fill(addresses[1])
        add.click()
        roles.first.select_option("editor")
        reset.press("Enter")
        check_phase(form, "editing", 1)
        expect(first).to_be_focused()
        expect(first).to_have_value("")
        expect(roles).to_have_value("viewer")
        assert not state(first)["filled"] and state(remove)["disabled"]
        assert fixture.evaluate("""f => {
            const old = f.a.root;
            const add = old.querySelector('[data-gpui-part="add"]');
            const email = old.querySelector("input");
            email.value = "test@example.invalid";
            f.a.destroy();
            if (email.value) return false;
            const snapshot = old.outerHTML;
            f.a = f.mount();
            add.click();
            old.dispatchEvent(new Event("submit", {cancelable:true}));
            return !old.isConnected && old.outerHTML === snapshot;
        }""")
        check_phase(form, "editing", 1)
        expect(first).to_have_value("")
        first.fill(addresses[0])
        form.evaluate("""form => {
            const field = form.querySelector("input");
            field.disabled = true;
            form.requestSubmit();
            field.disabled = false;
        }""")
        check_phase(form, "editing", 1)
        assert part(other, "email").input_value() == addresses[1]
        part(other, "preview").click()
        check_phase(other, "preview", 1)
        private()
    finally:
        fixture.evaluate("f => { f.a.destroy(); f.b.destroy(); f.host.remove(); }")
        fixture.dispose()
