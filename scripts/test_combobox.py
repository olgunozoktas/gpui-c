"""Direct-import browser regression tests for the standalone HTML combobox."""
import shutil
import threading
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import expect, sync_playwright

from test_tab_keys import Handler

KIT = Path(__file__).resolve().parents[1] / "ui-kit"


def fixture(page, url, mode):
    page.goto(url + "package.json")
    page.set_content(f"""
        <link rel="stylesheet" href="./kit.css">
        <link rel="stylesheet" href="./combobox.css">
        <body class="gk" data-mode="{mode}">
        <form id="owner" novalidate>
          <fieldset id="group"><div id="host"></div></fieldset>
          <button type="submit">Submit</button><button type="reset">Restore</button>
        </form>
        <form id="other"><div id="sibling"></div></form>
        <dialog><button>Close</button></dialog>
    """)
    page.evaluate("""async () => {
        const {mountCombobox} = await import('./combobox.js');
        const options = Array.from({length:1001}, (_, i) => ({
            key:'k'+i, label:'Sample '+String(i).padStart(4, '0'),
            detail:'Detail '+i, disabled:[0, 2, 1000].includes(i)
        }));
        window.changes = [];
        window.createCombo = () => mountCombobox(host, {options, required:true,
            label:'Choose one', hint:'Use the list', placeholder:'Filter',
            onChange:key => changes.push(key)});
        window.combo = createCombo();
        window.peer = mountCombobox(sibling, {options, value:'k3'});
        window.field = host.querySelector('[role=combobox]');
        window.inputId = field.dataset.gpuiId;
        window.activeRow = () => document.getElementById(field.getAttribute('aria-activedescendant'));
        window.rows = () => [...host.querySelectorAll('[role=option]')];
        window.submissions = 0;
        document.addEventListener('submit', event => {
            if (!event.defaultPrevented) submissions++;
            event.preventDefault();
        });
        window.tick = () => new Promise(resolve => setTimeout(resolve, 0));
    }""")
    field = page.locator("#host").get_by_role("combobox", name="Choose one", exact=True)
    expect(field).to_have_attribute("placeholder", "Filter")
    expect(field).to_have_accessible_description("Use the list")
    assert page.evaluate("""() => combo.root.matches('.gk-combobox') &&
        combo.value === null && !combo.errors().length && peer.value === 'k3' &&
        inputId && field.dataset.gpuiPart === 'input' && field.dataset.gpuiAction === 'set' &&
        combo.inspect(inputId).id === inputId && combo.inspect('missing') === null &&
        new Set([...document.querySelectorAll('[id]')].map(n => n.id)).size ===
          document.querySelectorAll('[id]').length""")
    return field


def keyboard(page, field):
    def active(index):
        assert page.evaluate("""index => {
            const list = document.getElementById(field.getAttribute('aria-controls'));
            const row = activeRow();
            if (!list || !host.contains(list) || !list.matches('[role=listbox]') ||
                !row || !list.contains(row) || !row.matches('[role=option]') ||
                row.dataset.gpuiPart !== 'option' || !row.getClientRects().length ||
                !row.textContent.includes('Sample '+String(index).padStart(4, '0'))) return false;
            const id = row.dataset.gpuiId, info = combo.inspect(id);
            return id && info?.id === id && !info.disabled && document.activeElement === field &&
                field.getAttribute('aria-expanded') === 'true' &&
                JSON.parse(field.dataset.gpuiState).expanded && rows().length <= 100 &&
                new Set(rows().map(n => n.dataset.gpuiId)).size === rows().length;
        }""", index), index

    def closed():
        assert page.evaluate("""() => field.getAttribute('aria-expanded') === 'false' &&
            !field.getAttribute('aria-activedescendant') &&
            !JSON.parse(field.dataset.gpuiState).expanded""")
        expect(page.locator("#host").get_by_role("listbox")).to_be_hidden()

    closed()
    field.focus()
    page.keyboard.press("ArrowUp")
    active(999)
    page.keyboard.press("Shift+Tab")
    closed()
    field.focus()
    page.keyboard.press("ArrowDown")
    active(1)
    assert page.evaluate("""() => {
        window.oldRow = activeRow();
        window.oldId = oldRow.dataset.gpuiId;
        for (const node of [...rows(), field]) {
            const snapshot = combo.inspect(node.dataset.gpuiId);
            if (!snapshot || /Sample |Detail /.test(JSON.stringify([snapshot, node.dataset]))) return false;
        }
        const disabled = rows()[0];
        disabled.dispatchEvent(new MouseEvent('click', {bubbles:true}));
        return combo.inspect(disabled.dataset.gpuiId).disabled && !changes.length;
    }""")
    for key, index in [("ArrowDown", 3), ("ArrowUp", 1), ("End", 999)]:
        page.keyboard.press(key)
        active(index)
    assert page.evaluate("!oldRow.isConnected && combo.inspect(oldId) === null")
    page.keyboard.press("Home")
    active(1)
    assert page.evaluate("""() => {
        const live = activeRow();
        if (live.dataset.gpuiId !== oldId) return false;
        const impostor = live === oldRow ? live.cloneNode(true) : oldRow;
        live.replaceWith(impostor);
        impostor.click();
        const rejected = combo.inspect(oldId) === null && !changes.length;
        impostor.replaceWith(live);
        return rejected;
    }""")
    assert page.evaluate("""() => {
        const stale = activeRow();
        const id = stale.dataset.gpuiId;
        stale.id += "-old";
        field.value = "Sample 0003";
        field.dispatchEvent(new Event("input", {bubbles:true}));
        const list = activeRow().parentElement;
        list.append(stale);
        stale.click();
        const rejected = !combo.inspect(id) && !changes.length;
        stale.remove();
        return rejected;
    }""")
    page.keyboard.press("Escape")
    closed()
    expect(field).to_be_focused()
    assert page.evaluate("""() => {
        field.dispatchEvent(new CompositionEvent('compositionstart', {bubbles:true}));
        field.value = 'sAmPlE 099';
        field.dispatchEvent(new InputEvent('input', {bubbles:true, isComposing:true}));
        const enter = new KeyboardEvent('keydown', {key:'Enter', bubbles:true, cancelable:true});
        field.dispatchEvent(enter);
        if (enter.defaultPrevented || changes.length || activeRow()) return false;
        field.dispatchEvent(new CompositionEvent('compositionend', {bubbles:true}));
        return !changes.length;
    }""")
    active(990)
    assert page.evaluate("""() => {
        const before = activeRow();
        for (const key of ['ArrowDown', 'Enter', 'Escape']) {
            const event = new KeyboardEvent('keydown', {key, bubbles:true, cancelable:true, isComposing:true});
            field.dispatchEvent(event);
            if (event.defaultPrevented || activeRow() !== before) return false;
        }
        return !changes.length;
    }""")
    page.keyboard.press("Tab")
    closed()
    assert page.evaluate("document.activeElement !== field && !changes.length")
    field.fill("Sample 0999")
    active(999)
    page.keyboard.press("Enter")
    closed()
    assert page.evaluate("""combo.value === 'k999' && field.value === 'Sample 0999' &&
        changes.length === 1 && changes[0] === 'k999' && !submissions""")
    field.fill("UnmatchedDraft")
    assert page.evaluate("""!rows().length && !activeRow() && combo.value === null &&
        changes.length === 2 && changes[1] === null""")
    field.fill("Sample 0003")
    active(3)
    page.locator("#host").get_by_role("option").click()
    assert page.evaluate("combo.value === 'k3' && changes.length === 3 && changes[2] === 'k3'")
    page.locator("#host [data-gpui-part=clear]").click()
    assert page.evaluate("combo.value === null && !field.value && changes.length === 4 && changes[3] === null")


def forms(page, field):
    field.fill("UnmatchedDraft")
    field.press("Escape")
    page.get_by_role("button", name="Submit").click()
    expect(field).to_be_focused()
    assert page.evaluate("""() => {
        const errors = combo.errors(), linked = [field.getAttribute('aria-describedby'),
            field.getAttribute('aria-errormessage')].filter(Boolean).join(' ').split(' ');
        if (submissions || errors.length !== 1 || Object.keys(errors[0]).sort().join() !== 'code,id' ||
            errors[0].id !== inputId || errors[0].code !== 'required' ||
            field.getAttribute('aria-invalid') !== 'true' || !JSON.parse(field.dataset.gpuiState).invalid ||
            !linked.some(id => {
                const node = document.getElementById(id);
                return node?.getClientRects().length && node.textContent.trim() &&
                    node.textContent.trim() !== 'Use the list';
            })) return false;
        errors[0].code = 'changed';
        return combo.errors()[0].code === 'required';
    }""")
    assert page.evaluate("""() => {
        const meta = [...host.querySelectorAll('*')].map(node => ({...node.dataset}));
        field.dataset.untrusted = 'UnmatchedDraft';
        Object.defineProperty(field, 'value', {configurable:true, get(){throw Error('read draft')}});
        try {
            const info = combo.inspect(inputId);
            const full = combo.inspect(inputId, {bounds:true, colors:true});
            delete field.dataset.untrusted;
            return info.focused && !('bounds' in info) && !('colors' in info) &&
                full.bounds.width > 0 && full.colors.color && info !== full &&
                !/UnmatchedDraft|Sample |Detail /.test(JSON.stringify([meta, info, full, combo.errors()]));
        } finally { delete field.value; }
    }""")
    assert page.evaluate("""() => {
        field.setAttribute('form', 'other');
        const rejected = combo.inspect(inputId) === null && !combo.errors().length;
        field.removeAttribute('form');
        group.disabled = true;
        const blocked = combo.inspect(inputId)?.disabled;
        group.disabled = false;
        host.inert = true;
        const inert = !combo.inspect(inputId) && !combo.errors().length;
        host.inert = false;
        const modal = document.querySelector('dialog');
        modal.showModal();
        const covered = !combo.inspect(inputId) && !combo.errors().length;
        modal.close();
        return rejected && blocked && inert && covered && !combo.inspect(inputId).disabled;
    }""")
    field.fill("Sample 0001")
    field.press("Enter")
    assert page.evaluate("combo.value === 'k1' && !combo.errors().length && field.getAttribute('aria-invalid') !== 'true'")
    page.get_by_role("button", name="Submit").click()
    assert page.evaluate("submissions === 1")
    page.evaluate("owner.addEventListener('reset', e => e.preventDefault(), {once:true})")
    page.get_by_role("button", name="Restore").click()
    page.evaluate("tick()")
    assert page.evaluate("combo.value === 'k1' && field.value === 'Sample 0001'")
    page.get_by_role("button", name="Restore").press("Enter")
    page.evaluate("tick()")
    assert page.evaluate("""combo.value === null && !field.value && !combo.errors().length &&
        !JSON.parse(field.dataset.gpuiState).filled""")
    assert page.evaluate("""async () => {
        owner.reset();
        field.focus();
        field.value = 'Sample 0003';
        field.dispatchEvent(new Event('input', {bubbles:true}));
        await tick();
        return field.value === 'Sample 0003' && !!activeRow() && JSON.parse(field.dataset.gpuiState).filled;
    }""")
    field.press("Enter")
    page.locator("#host [data-gpui-part=reset]").click()
    assert page.evaluate("combo.value === null && !field.value && !combo.errors().length")


def teardown(page):
    assert page.evaluate("""async () => {
        if (peer.value !== 'k3') return false;
        const peerField = sibling.querySelector('[role=combobox]');
        sibling.querySelector('[data-gpui-part=clear]').click();
        if (peer.value !== null) return false;
        peer.reset();
        for (const prop of ["readOnly","disabled"]) {
            peerField[prop] = true;
            sibling.querySelector('[data-gpui-part="clear"]').click();
            sibling.querySelector('[data-gpui-part="toggle"]').click();
            if (peer.value !== "k3" || peerField.ariaExpanded !== "false" ||
                !peer.inspect(peerField.dataset.gpuiId)?.disabled) return false;
            peerField[prop] = false;
        }
        peerField.addEventListener("focus",()=>field.focus(),{once:true});
        field.focus();
        sibling.querySelector('[data-gpui-part="toggle"]').click();
        if (document.activeElement !== field || peerField.ariaExpanded !== "false") return false;
        if (peer.value !== 'k3' || peerField.value !== 'Sample 0003') return false;
        field.focus();
        field.value = 'Sample 0003';
        field.dispatchEvent(new Event('input', {bubbles:true}));
        const stale = activeRow();
        owner.reset();
        combo.destroy();
        if (host.childElementCount || combo.inspect(inputId) !== null || combo.errors().length) return false;
        const next = createCombo(), count = changes.length;
        const nextField = next.root.querySelector('[role=combobox]');
        nextField.focus();
        nextField.value = 'Sample 0001';
        nextField.dispatchEvent(new Event('input', {bubbles:true}));
        stale.click();
        combo.reset();
        combo.destroy();
        await tick();
        if (!next.root.isConnected || changes.length !== count || next.value !== null ||
            nextField.value !== 'Sample 0001' || peer.value !== 'k3') return false;
        next.destroy();
        peer.destroy();
        if (peer.value !== null || peerField.value || field.value || combo.root.querySelector("[role=option]")) return false;
        return !host.childElementCount && !sibling.childElementCount;
    }""")


def option_snapshot(page):
    page.evaluate("""async () => {
        const {mountCombobox} = await import("./combobox.js");
        const options = [
            {key:"original-a", label:"First"},
            {key:"original-b", label:"Same", detail:"Café East", disabled:true},
            {key:"original-c", label:"Same", detail:"Café West", disabled:false}
        ];
        function rejects(source, value, kind) {
            try { mountCombobox(host, {options:source, value}); }
            catch (error) {
                if (error instanceof kind && !host.childNodes.length) return;
            }
            throw Error("Invalid source must fail before mount");
        }
        for (const overrides of [{key:"original-a"}, {key:""}, {key:1}, {label:"   "},
                                 {label:null}, {detail:1}, {disabled:0}]) {
            rejects([...options, {key:"tail", label:"Last", ...overrides}], "original-a", TypeError);
        }
        rejects([...options,,], null, TypeError);
        rejects(options, "original-b", RangeError);
        rejects(options, "missing", RangeError);

        // Array iterators can produce fewer or more items than the length hint.
        for (const length of [0, 5]) {
            const source = new Array(length);
            source[Symbol.iterator] = function* () { yield* options; };
            const iterated = mountCombobox(host, {options:source, value:"original-c"});
            host.querySelector("input").click();
            if (rows().length !== 3 || iterated.value !== "original-c") throw Error("Iterator length");
            iterated.destroy();
        }
        const highlighted = () => document.getElementById(host.querySelector("input").getAttribute("aria-activedescendant"));
        const events = [];
        const picker = mountCombobox(host, {options, value:"original-a", onChange:key => events.push(key)});
        // Mutate both the records and their container before the first render of any option.
        for (const item of options) {
            item.key += "-new";
            item.label = "Changed";
            item.detail = "Replacement";
            item.disabled = !item.disabled;
        }
        options.reverse();
        options.pop();
        const input = host.querySelector("input");
        input.focus();
        input.click();
        const original = rows();
        if (original.length !== 3 || picker.value !== "original-a" || input.value !== "First")
            throw Error("Initial snapshot");
        const id = original[2].dataset.gpuiId;
        function search(text) {
            input.value = text;
            input.dispatchEvent(new Event("input", {bubbles:true}));
            return rows();
        }
        const [blocked, target] = search("  cAFÉ  ");
        if (rows().length !== 2 || highlighted() !== target || target.dataset.gpuiId !== id ||
            !picker.inspect(id)?.active || !picker.inspect(blocked.dataset.gpuiId)?.disabled ||
            !target.textContent.includes("Café West")) throw Error("Filtered snapshot");
        blocked.click();
        if (picker.value !== null || events.length !== 1 || events[0] !== null)
            throw Error("Disabled snapshot");
        if (search("café e").length !== 1 || highlighted() || picker.inspect(id) ||
            search("café ex").length || search("Replacement").length)
            throw Error("Narrowed search");
        const [choice] = search("same café w");
        if (rows().length !== 1 || choice.dataset.gpuiId !== id || highlighted() !== choice)
            throw Error("Search after miss");
        choice.click();
        if (picker.value !== "original-c" || input.value !== "Same" ||
            events.length !== 2 || events[1] !== "original-c") throw Error("Selection snapshot");
        picker.reset();
        if (picker.value !== "original-a" || input.value !== "First") throw Error("Reset snapshot");
        picker.destroy();

        const next = mountCombobox(host, {options});
        host.querySelector("input").click();
        choice.click();
        if (rows().length !== 2 || highlighted() !== rows()[1] || next.inspect(id) ||
            next.value !== null || !rows()[1].textContent.includes("Replacement"))
            throw Error("Remount snapshot");
        rows()[1].click();
        if (next.value !== "original-b-new") throw Error("Remount key");
        next.destroy();
    }""")


def check(browser, url, width, mode):
    page = browser.new_page(viewport={"width": width, "height": 850}, has_touch=width < 768)
    errors = []
    page.on("pageerror", lambda error: errors.append(error.name))
    field = fixture(page, url, mode)
    keyboard(page, field)
    forms(page, field)
    teardown(page)
    option_snapshot(page)
    page.evaluate("""async () => {
        const {mountCombobox} = await import("./combobox.js");
        const options = Array.from({length:18}, (_,i)=>({
            key:"region-"+i, label:"Same", detail:"Region "+i, disabled:i>=8 && i<16
        }));
        let picker = mountCombobox(host, {options, value:"region-1"});
        const field = host.querySelector("input");
        field.focus();
        field.click();
        const part = name => host.querySelector('[data-gpui-part="'+name+'"]');
        part("next").click();
        if (field.hasAttribute("aria-activedescendant")) throw Error("Disabled page");
        part("next").click();
        if (part("option").ariaPosInSet !== "17") throw Error("Next page");
        part("option").click();
        if (picker.value !== "region-16") throw Error("Duplicate labels");
        owner.reset();
        if (picker.value !== "region-1") throw Error("Immediate reset read");
        picker.destroy();
        picker = mountCombobox(host, {options, onChange(){picker.destroy();}});
        host.querySelector("input").click();
        part("option").click();
        if (host.childElementCount) throw Error("Reentrant destroy");
        picker = mountCombobox(host, {options:[]});
        host.querySelector("input").click();
        if (part("empty").hidden || part("option")) throw Error("Empty result");
        picker.destroy();
    }""")
    assert not errors, errors
    page.close()
    print(width, mode, "combobox checks passed")


if __name__ == "__main__":
    handler = partial(Handler, directory=str(KIT))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = p.chromium.launch(executable_path=shutil.which("chromium"))
        for width in (1360, 390):
            for mode in ("light", "dark"):
                check(browser, f"http://127.0.0.1:{server.server_port}/", width, mode)
        browser.close()
        server.shutdown()
