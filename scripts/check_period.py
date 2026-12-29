"""Gallery and standalone checks for the HTML date range picker."""
import json

from playwright.sync_api import expect


def check_period(page):
    root = page.locator('#period [data-gpui-scope="date-range-picker"]')
    expect(root).to_have_attribute("data-gpui-component", "date-range-picker")
    assert root.evaluate("""el => {
        const buttons = [...el.querySelectorAll('button')];
        return el.scrollWidth <= el.clientWidth &&
            new Set(buttons.map(b => b.dataset.gpuiId)).size === buttons.length &&
            buttons.every(({dataset:d}) => d.gpuiId && d.gpuiAction &&
                JSON.parse(d.gpuiActions).includes(d.gpuiAction) && d.gpuiState);
    }""")

    def day(date):
        return root.locator(f'button[data-gpui-part="day"][data-date="{date}"]')

    def selected(node):
        state = json.loads(node.get_attribute("data-gpui-state"))
        return state["pressed"]

    assert selected(day("2024-02-12")) and selected(day("2024-02-16"))
    reset = root.locator('[data-gpui-part="reset"]')
    reset.click()
    leap = day("2024-02-29")
    expect(leap).to_be_visible()
    identity = leap.get_attribute("data-gpui-id")
    day("2024-02-28").press("ArrowRight")
    expect(leap).to_be_focused()
    leap.press("Enter")
    assert selected(leap) is True
    leap.press("ArrowRight")
    march = day("2024-03-01")
    expect(march).to_be_focused()
    march.press("Enter")
    assert selected(march) is True
    root.locator('[data-gpui-part="previous"]').click()
    expect(leap).to_have_attribute("data-gpui-id", identity)
    assert selected(leap) is True
    root.locator('[data-gpui-part="next"]').click()
    assert selected(march) is True
    reset.click()
    expect(root.locator('[aria-pressed="true"]')).to_have_count(0)

    result = page.evaluate("""async () => {
        const {mountDateRangePicker} = await import('./period.js');
        const host = document.body.appendChild(document.createElement('div'));
        try {
            const events = [];
            const options = {month:'2024-02', onChange:v => events.push({...v})};
            const picker = mountDateRangePicker(host, options);
            const date = iso => picker.root.querySelector('button[data-date="' + iso + '"]');
            date('2024-02-29').click();
            const partial = {...picker.value};
            date('2024-02-27').click();
            const reverse = {...picker.value};
            const change = events.at(-1);
            picker.reset();
            const reset = {...picker.value};
            date('2024-02-29').click();
            picker.root.querySelector('[data-gpui-part=next]').click();
            date('2024-03-02').click();
            const cross = {...picker.value};
            const stale = date('2024-03-03');
            const count = events.length;
            picker.destroy();
            const again = mountDateRangePicker(host, options);
            stale.click();
            const clean = events.length === count && again.value.start === null;
            again.destroy();
            return {partial, reverse, change, reset, cross, clean:clean && !host.childElementCount};
        } finally { host.remove(); }
    }""")
    assert result["partial"] == {"start": "2024-02-29", "end": None}
    assert result["reverse"] == result["change"] == {"start": "2024-02-27", "end": "2024-02-29"}
    assert result["reset"] == {"start": None, "end": None}
    assert result["cross"] == {"start": "2024-02-29", "end": "2024-03-02"}
    assert result["clean"]
