"""Exercise keyboard text replacement and masked code metadata."""
from playwright.sync_api import expect


def check_code_input(page):
    code = page.locator("#example-otp-input input")
    code.focus()
    code.select_text()
    page.keyboard.insert_text("123 456")
    assert code.evaluate("el => el.value === '123456' && el.selectionStart === 6"), "Formatted insertion truncated"

    def replace(text, expected, first, last):
        code.evaluate("el => el.setSelectionRange(2, 4)")
        page.keyboard.insert_text(text)
        assert code.evaluate("""(el, [value, first, last]) =>
            el.value === value && el.selectionStart === first && el.selectionEnd === last &&
            JSON.parse(el.dataset.gpuiState).filled &&
            JSON.parse(el.closest("section").dataset.gpuiState).complete &&
            !JSON.stringify(el.dataset).includes(value)
        """, [expected, first, last]), "Incorrect code replacement or agent state"

    replace("x", "123456", 2, 4)
    replace("8-9", "128956", 4, 4)
    replace("９-０-１", "129056", 4, 4)
    replace("٣۴", "123456", 4, 4)
    replace("67", "126756", 4, 4)
    code.press("Backspace")
    code.press("Tab")
    expect(code).to_have_attribute("aria-invalid", "true")
    code.focus()
    code.evaluate("el => el.setSelectionRange(3, 3)")
    page.keyboard.insert_text(" 7 ")
    assert code.evaluate("""el => el.value === '126756' && !el.dataset.gpuiError &&
        !JSON.parse(el.dataset.gpuiState).invalid && el.selectionStart === 4""")

    assert code.evaluate("""el => {
        const action = (text, cancel = false) => {
            const event = new InputEvent('beforeinput', {
                bubbles:true, cancelable:true, inputType:'insertReplacementText', data:text
            });
            if (cancel) event.preventDefault();
            el.dispatchEvent(event);
        };
        const original = el.value;
        el.select();
        action('4 5', true);
        if (el.value !== original) return false;
        for (const key of ['readOnly', 'disabled']) {
            el[key] = true;
            action('4 5');
            el[key] = false;
            if (el.value !== original) return false;
        }
        el.select();
        let updates = 0;
        el.addEventListener('input', () => updates++, {once:true});
        action('４５６ ٧٨٩');
        return updates === 1 && el.value === '456789' && el.selectionStart === 6;
    }"""), "Replacement must respect canceled, readonly and disabled edits"
    page.locator("#example-otp-input button").click()
    expect(code).to_have_value("")

    # Repeat the bounded selection model in the DOM with real edit handlers.
    assert code.evaluate("""el => {
        const card = el.closest("section");
        for (let length = 0; length <= 6; ++length) {
            const value = "012345".slice(0, length);
            for (let start = 0; start <= length; ++start) {
                for (let end = start; end <= length; ++end) {
                    for (let n = 0; n <= 7; ++n) {
                        el.value = value;
                        el.dispatchEvent(new Event("input", {bubbles:true}));
                        el.setSelectionRange(start, end);
                        const incoming = "9876543".slice(0, n);
                        const data = new DataTransfer();
                        data.setData("text/plain", incoming.split("").join("-") || "x");
                        el.dispatchEvent(new ClipboardEvent("paste", {
                            clipboardData:data, cancelable:true, bubbles:true
                        }));
                        const taken = incoming.slice(0, 6 - length + end - start);
                        const result = taken ? value.slice(0, start) + taken + value.slice(end) : value;
                        if (el.value !== result || el.selectionStart !== start + taken.length ||
                            el.selectionEnd !== (taken ? start + taken.length : end) ||
                            JSON.parse(card.dataset.gpuiState).complete !== (result.length === 6) ||
                            JSON.parse(el.dataset.gpuiState).filled !== Boolean(result)) return false;
                    }
                }
            }
        }
        el.value = "１-２３";
        el.dispatchEvent(new InputEvent("input", {isComposing:true, bubbles:true}));
        if (el.value !== "１-２３") return false;
        el.dispatchEvent(new CompositionEvent("compositionend", {bubbles:true}));
        if (el.value !== "123") return false;
        el.value = "12345a";
        el.focus();
        el.blur();
        return !JSON.parse(card.dataset.gpuiState).complete &&
            JSON.parse(el.dataset.gpuiState).invalid;
    }"""), "Selection, composition or silent invalid draft mismatch"
    page.locator("#example-otp-input button").click()
