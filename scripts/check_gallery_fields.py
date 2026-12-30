"""Exercise validation, paste and per-card reset in the mounted fields gallery."""
import json
import re

from playwright.sync_api import expect


def check_gallery_fields(page):
    def card(slug):
        return page.locator(f'#fields [data-gpui-scope="{slug}"]')

    def state(node):
        return json.loads(node.get_attribute("data-gpui-state"))

    def malformed(field, hint):
        expect(field).to_have_attribute("aria-invalid", "true")
        expect(field).to_have_attribute("data-gpui-error", "malformed")
        assert state(field)["invalid"] is True
        text = field.evaluate(r"""el => el.getAttribute('aria-describedby')?.split(/\s+/)
            .map(id => document.getElementById(id))
            .filter(node => node && node.getClientRects().length && el.closest('section').contains(node))
            .map(node => node.innerText).join(' ')""")
        assert text and re.search(hint, text, re.I), text

    def corrected(field):
        expect(field).not_to_have_attribute("aria-invalid", "true")
        assert field.get_attribute("data-gpui-error") is None
        assert not state(field).get("invalid")
        assert field.evaluate("""el => el.validity.valid &&
            !document.getElementById(el.getAttribute('aria-describedby'))?.textContent""")

    def reset(slug):
        card(slug).locator('[data-gpui-action="reset"]').press("Enter")

    otp = card("otp-input").locator("input")
    quantity = card("number-input").locator("input")
    filename = card("file-name").locator("input")
    density = card("radio").get_by_role("radiogroup")
    compact = density.get_by_role("radio", name="Compact")
    roomy = density.get_by_role("radio", name="Roomy")

    def selection(index):
        assert state(card("radio"))["selected"] == index
        for i, radio in enumerate((compact, roomy)):
            expect(radio).to_be_checked(checked=i == index)
            assert state(radio)["checked"] is (i == index)

    def private_values():
        assert page.locator("#fields").evaluate(r"""root => [root, ...root.querySelectorAll('*')].every(el =>
            !/482917|482 917|private\/folder/.test(JSON.stringify(el.dataset)))""")

    otp.fill("")
    otp.press("a")
    expect(otp).to_have_value("")
    assert state(otp)["filled"] is False
    assert otp.evaluate("""el => {
        const data = new DataTransfer();
        data.setData('text/plain', '482 917');
        const paste = new ClipboardEvent('paste', {clipboardData:data, bubbles:true, cancelable:true});
        el.dispatchEvent(paste);
        return paste.defaultPrevented && el.value === '482917';
    }"""), "Formatted paste must insert all six digits"
    assert state(otp)["filled"] is True and state(card("otp-input"))["complete"] is True

    private_values()
    for field, value, hint in ((quantity, "100", "99"), (filename, "private/folder.txt", r"slash|separator|/"),
                               (otp, "482", r"6|six")):
        field.fill(value)
        field.press("Tab")
        malformed(field, hint)

    private_values()
    selection(0)
    compact.press("ArrowRight")
    selection(1)
    reset("number-input")
    expect(quantity).to_have_value("3")
    corrected(quantity)
    malformed(filename, r"slash|separator|/")
    malformed(otp, r"6|six")
    selection(1)

    quantity.fill("100")
    quantity.press("Tab")
    malformed(quantity, "99")
    for field, value in ((quantity, "99"), (filename, "notes.txt"), (otp, "482917")):
        field.fill(value)
        corrected(field)
    reset("radio")
    selection(0)
    expect(quantity).to_have_value("99")
    expect(filename).to_have_value("notes.txt")
    expect(otp).to_have_value("482917")
    for slug in ("number-input", "file-name", "otp-input"):
        reset(slug)
    assert state(otp)["filled"] is False and state(card("otp-input"))["complete"] is False

    assert page.evaluate("""async () => {
        const {mountFields} = await import('./fields.js');
        const form = document.body.appendChild(document.createElement('form'));
        const host = form.appendChild(document.createElement('div'));
        const app = mountFields(host);
        const state = el => JSON.parse(el.dataset.gpuiState);
        const tick = () => new Promise(done => setTimeout(done, 0));
        const filename = host.querySelector('[data-gpui-scope="file-name"] input');
        const quantity = host.querySelector('input[type=number]');
        const card = filename.closest('section');
        filename.value = 'a/b';
        filename.dispatchEvent(new Event('input', {bubbles:true}));
        quantity.value = '42';
        form.addEventListener('reset', e => e.preventDefault(), {once:true});
        form.reset();
        await tick();
        if (state(card).valid || !state(filename).invalid || quantity.value !== '42') return false;
        form.reset();
        await tick();
        if (!state(card).valid || state(card).filled || state(filename).invalid ||
            filename.dataset.gpuiError || quantity.value !== '3' || state(quantity).value !== 3) return false;
        form.reset();
        app.destroy();
        const replacement = host.appendChild(document.createElement('input'));
        app.reset();
        await tick();
        form.remove();
        return !replacement.dataset.gpuiId;
    }"""), "Native form reset or field teardown failed"
