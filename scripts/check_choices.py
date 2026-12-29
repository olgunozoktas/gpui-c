"""Playwright checks for the two standalone choice controls."""
import json

from playwright.sync_api import expect


def check_choices(page):
    tags = page.locator('#kit-gallery [data-gpui-scope="tag-input"]')
    field = tags.get_by_role("textbox")
    edits = tags.locator('[data-gpui-action="edit"]')
    expect(edits).to_have_count(2)
    field.fill("PrivateTag1029")
    field.press("Enter")
    expect(edits).to_have_count(3)
    expect(field).to_be_focused()
    assert tags.evaluate("""root => [root, ...root.querySelectorAll('*')].every(el =>
        !JSON.stringify(el.dataset).includes('PrivateTag1029'))""")
    field.fill(" privatetag1029 ")
    field.press("Enter")
    expect(edits).to_have_count(3)
    field.press("Escape")
    before = edits.last.get_attribute("data-gpui-id")
    edits.last.click()
    expect(field).to_have_value("PrivateTag1029")
    field.fill("Edited")
    field.press("Enter")
    expect(edits.last).to_have_text("Edited")
    expect(edits.last).to_have_attribute("data-gpui-id", before)
    field.press("Backspace")
    remove = tags.locator('[data-gpui-action="remove"]').last
    expect(remove).to_be_focused()
    remove.press("Space")
    expect(edits).to_have_count(2)
    expect(field).to_be_focused()
    assert json.loads(tags.get_attribute("data-gpui-state")) == {"count": 2, "editing": False}

    multi = page.locator('#kit-gallery [data-gpui-scope="multi-select"]')
    filters = multi.locator('[data-gpui-action="toggle"]')
    filters.first.press("End")
    expect(filters.last).to_be_focused()
    filters.last.press("ArrowRight")
    expect(filters.first).to_be_focused()
    filters.first.press("Space")
    expect(filters.first).to_have_attribute("aria-pressed", "true")
    expect(filters.nth(1)).to_have_attribute("aria-pressed", "true")
    assert json.loads(filters.first.get_attribute("data-gpui-state"))["pressed"]
    clear = multi.locator('[data-gpui-action="clear"]')
    clear.click()
    expect(clear).to_be_disabled()
    expect(filters.first).to_be_focused()
    expect(multi.locator('[aria-pressed="true"]')).to_have_count(0)
    for i in (1, 2):
        filters.nth(i).press("Enter")
    assert json.loads(multi.get_attribute("data-gpui-state"))["count"] == 2

    assert page.evaluate("""async () => {
        const {mountTagInput, mountMultiSelect, mountChoices} = await import('./choices.js');
        const host = document.createElement('div');
        document.body.append(host);
        const events = [];
        const onChange = values => { events.push([...values]); values.length = 0; };
        const a = mountTagInput(host, {value:['Review'], onChange});
        const b = mountMultiSelect(host, {options:['One','Two'], onChange});
        const toggle = b.root.querySelector('[data-gpui-action=toggle]');
        toggle.click();
        a.root.querySelector('[data-gpui-action=remove]').click();
        if (a.value.length || b.value[0] !== 'One') return false;
        a.destroy();
        b.destroy();
        toggle.click();
        const pair = mountChoices(host);
        pair.destroy();
        const empty = !host.childElementCount;
        host.remove();
        return empty && JSON.stringify(events) === '[["One"],[]]';
    }""")
