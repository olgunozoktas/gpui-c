"""Exercise two independent callback-backed settings forms."""
import json
import re
from uuid import uuid4

from playwright.sync_api import expect


FORM = 'form[data-gpui-scope="settings"]'


def part(form, key):
    return form.locator(f'[data-gpui-part="{key}"]')


def state(node):
    return json.loads(node.get_attribute("data-gpui-state"))


def phase(form, value):
    expect(form).to_have_attribute("data-gpui-state", re.compile(fr'"phase"\s*:\s*"{value}"'))


def control_ids(form):
    ids = [form.get_attribute("data-gpui-id")]
    for key in ("name", "appearance", "notifications", "save", "discard"):
        node = part(form, key)
        expect(node).to_have_accessible_name(re.compile(r"\S"))
        action = node.get_attribute("data-gpui-action")
        assert action and action in json.loads(node.get_attribute("data-gpui-actions"))
        assert state(node)["disabled"] == node.is_disabled()
        ids.append(node.get_attribute("data-gpui-id"))
    assert all(ids)
    return ids


def check_settings(page):
    samples = [uuid4().hex for _ in range(3)]
    requests, leaks = [], []

    def observe(request):
        if request.resource_type in ("document", "fetch", "xhr", "ping"):
            requests.append(request.resource_type)

    def console(message):
        if any(sample in message.text for sample in samples):
            leaks.append(message.type)

    page.on("request", observe)
    page.on("console", console)
    try:
        check_mounts(page, samples)
        assert not requests and not leaks
        assert all(sample not in page.url for sample in samples)
    finally:
        page.remove_listener("request", observe)
        page.remove_listener("console", console)


def check_mounts(page, samples):
    fixture = page.evaluate_handle("""async ([name, draft, error]) => {
        const {mountSettings} = await import("./settings.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.id = "settings-test";
        const value = {name, appearance:"system", notifications:true};
        for (const change of [{name:"  "}, {name:"a\\nb"}, {name:"a".repeat(81)},
                              {appearance:"other"}, {notifications:1}]) {
            let rejected = false;
            try { mountSettings(host, {value:{...value, ...change}}).destroy(); }
            catch (reason) { rejected = reason instanceof TypeError; }
            if (!rejected || host.childElementCount) throw Error("Invalid initial settings");
        }
        const calls = [];
        const onSave = (data, {signal}) => new Promise((resolve, reject) => {
            calls.push({data, signal, resolve, reject:() => reject(Error(error))});
        });
        const [left, right] = ["dark", "light"].map(mode => {
            const node = host.appendChild(document.createElement("div"));
            node.className = "gk";
            node.dataset.mode = mode;
            return node;
        });
        left.dir = "rtl";
        left.style.width = "300px";
        const mount = () => mountSettings(left, {value, onSave});
        const a = mount();
        a.root.querySelector("label").textContent = "Arbeitsbereichseinstellungen".repeat(4);
        const b = mountSettings(right, {value, onSave:() => {throw Error(error)}});
        return {host, a, b, mount, calls, draft};
    }""", samples)
    forms = page.locator("#settings-test").locator(FORM)
    form, other = forms.first, forms.last
    name, appearance, notifications, save, discard = (
        part(form, key) for key in ("name", "appearance", "notifications", "save", "discard")
    )

    def private():
        assert fixture.evaluate("(f, values) => values.every(s => !f.host.outerHTML.includes(s))", samples)

    try:
        expect(forms).to_have_count(2)
        phase(form, "clean")
        ids = control_ids(form)
        all_ids = ids + control_ids(other)
        assert len(all_ids) == len(set(all_ids))
        assert fixture.evaluate("""({a}) => getComputedStyle(a.root).direction === "rtl" &&
            a.root.parentNode.scrollWidth <= a.root.parentNode.clientWidth""")
        private()
        name.focus()
        fixture.evaluate("({a}) => a.root.parentNode.style.width = '100%'")
        expect(name).to_be_focused()
        assert control_ids(form) == ids
        expect(save).to_be_disabled()
        expect(discard).to_be_disabled()
        name.fill("x" * 80)
        phase(form, "dirty")
        form.evaluate("el => el.reset()")
        phase(form, "clean")
        assert name.input_value() == samples[0]
        for invalid in ("", "   ", "x" * 81):
            name.fill(invalid)
            save.press("Enter")
            phase(form, "invalid")
            expect(name).to_be_focused()
            expect(name).to_have_attribute("aria-invalid", "true")
            assert name.evaluate(r"""el => (el.getAttribute("aria-describedby") || "").split(/\s+/)
                .some(id => {
                    const error = document.getElementById(id);
                    return error && el.form.contains(error) && error.matches("[role=alert]") &&
                        error.getClientRects().length &&
                        error.innerText.trim();
                })""")
            assert fixture.evaluate("f => !f.calls.length")

        name.fill(samples[1])
        name.press("Tab")
        expect(appearance).to_be_focused()
        appearance.select_option("dark")
        appearance.press("Tab")
        expect(notifications).to_be_focused()
        notifications.press("Space")
        phase(form, "dirty")
        phase(other, "clean")
        assert state(name)["filled"] and not state(notifications)["checked"]
        assert state(appearance)["index"] == appearance.evaluate("el => el.selectedIndex")
        private()
        name.press("Enter")
        phase(form, "saving")
        for control in (save, discard, name, appearance, notifications):
            expect(control).to_be_disabled()
        expect(form.get_by_role("status")).to_be_focused()
        assert control_ids(form) == ids
        private()
        form.evaluate("el => el.dispatchEvent(new Event('submit', {bubbles:true, cancelable:true}))")
        assert fixture.evaluate("""({calls, draft}) => calls.length === 1 &&
            calls[0].data.name === draft && calls[0].data.appearance === "dark" &&
            calls[0].data.notifications === false && !calls[0].signal.aborted""")
        fixture.evaluate("f => f.calls[0].reject()")
        phase(form, "rejected")
        expect(save).to_be_focused()
        expect(form.get_by_role("status")).to_contain_text("Could not save")
        assert name.input_value() == samples[1]
        private()
        save.press("Enter")
        phase(form, "saving")
        assert fixture.evaluate("f => f.calls.length === 2")
        fixture.evaluate("f => f.calls[1].resolve()")
        phase(form, "saved")
        name.fill(samples[0])
        appearance.select_option("light")
        notifications.press("Space")
        discard.press("Enter")
        phase(form, "clean")
        assert name.input_value() == samples[1]
        expect(appearance).to_have_value("dark")
        expect(notifications).not_to_be_checked()
        assert not state(notifications)["checked"]
        assert control_ids(form) == ids
        padded = " " + samples[0] + " "
        part(other, "name").fill(padded)
        part(other, "name").press("Enter")
        phase(other, "rejected")
        expect(part(other, "save")).to_be_focused()
        expect(part(other, "discard")).to_be_enabled()
        assert part(other, "name").input_value() == padded
        part(other, "name").fill(samples[1])
        part(other, "save").click()
        phase(other, "rejected")
        private()
        name.fill(samples[0])
        save.click()
        phase(form, "saving")
        assert fixture.evaluate("""async f => {
            const stale = f.a.root;
            f.a.destroy();
            if (stale.isConnected || !f.calls[2].signal.aborted) return false;
            const snapshot = stale.outerHTML;
            f.a = f.mount();
            stale.dispatchEvent(new Event("submit", {cancelable:true}));
            f.calls[2].resolve();
            await new Promise(resolve => setTimeout(resolve, 0));
            return f.calls.length === 3 && f.a.root.isConnected && stale.outerHTML === snapshot;
        }""")
        phase(form, "clean")
        phase(other, "rejected")
        assert name.input_value() == samples[0]
        private()
    finally:
        fixture.evaluate("f => { f.a.destroy(); f.b.destroy(); f.host.remove(); }")
        fixture.dispose()
