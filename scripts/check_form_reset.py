"""Check native HTML reset timing independently of component controllers."""
from playwright.sync_api import expect


def check_form_reset(page):
    fixture = page.evaluate_handle("""async () => {
        const {connectControls} = await import('./agent.js');
        const host = document.createElement('div');
        host.id = 'reset-fixture';
        host.style.cssText = 'position:fixed;inset:0;z-index:99999;background:white';
        host.innerHTML = `
          <form data-gpui-scope="reset-test">
            <input aria-label="Draft">
            <textarea aria-label="Note"></textarea>
            <input type="checkbox" aria-label="Alerts" checked>
            <div role="radiogroup" aria-label="Level">
              <input type="radio" name="level" aria-label="Low">
              <input type="radio" name="level" aria-label="High" checked>
            </div>
            <select aria-label="Plan"><option>Basic</option><option selected>Plus</option></select>
            <input type="range" aria-label="Scale" value="35">
            <input type="number" aria-label="Count">
            <button type="reset">Restore</button>
          </form>`;
        const form = host.querySelector('form');
        const [draft, note, alerts, low, high, plan, scale, count] = form.elements;
        const group = form.querySelector('[role=radiogroup]');
        const sample = crypto.randomUUID();
        note.defaultValue = 'Default';
        const binding = connectControls(host);
        const controls = [...form.elements, group];
        const ids = controls.map(el => el.dataset.gpuiId);
        const events = [];
        for (const type of ['reset','input','change'])
            form.addEventListener(type, () => events.push(type));
        function edit() {
            draft.value = sample;
            note.value = '';
            alerts.checked = false;
            low.checked = true;
            plan.selectedIndex = 0;
            scale.value = '75';
            count.value = '4';
            for (const el of [draft, note, alerts, low, plan, scale, count])
                el.dispatchEvent(new Event('input', {bubbles:true}));
            events.length = 0;
        }
        const state = el => JSON.parse(el.dataset.gpuiState);
        const tick = () => new Promise(resolve => setTimeout(resolve, 0));
        function check(edited) {
            const index = edited ? 0 : 1;
            if (host.outerHTML.includes(sample)) throw Error('private draft exposed');
            if (!ids.every((id, i) => id && id === controls[i].dataset.gpuiId) ||
                new Set(ids).size !== ids.length) throw Error('unstable control IDs');
            if (draft.value !== (edited ? sample : '') || note.value !== (edited ? '' : 'Default') ||
                alerts.checked === edited || low.checked !== edited || high.checked === edited ||
                plan.selectedIndex !== index || scale.valueAsNumber !== (edited ? 75 : 35) ||
                count.value !== (edited ? '4' : '')) throw Error('unexpected native values');
            for (const [el, key, expected] of [
                [draft,'filled',edited], [note,'filled',!edited], [alerts,'checked',!edited],
                [low,'checked',edited], [high,'checked',!edited], [group,'index',index],
                [plan,'index',index], [scale,'value',edited ? 75 : 35], [count,'value',edited ? 4 : null]
            ]) {
                if (state(el)[key] !== expected) throw Error('stale ' + el.dataset.gpuiId + ' ' + key);
            }
        }
        document.body.append(host);
        return {host, form, binding, edit, check, events, tick, connectControls, state, draft, sample};
    }""")
    try:
        button = page.locator("#reset-fixture button")
        for activation in ("pointer", "keyboard", "method", "canceled"):
            fixture.evaluate("f => { f.edit(); f.check(true); }")
            if activation == "pointer":
                button.click()
            elif activation == "keyboard":
                button.press("Enter")
                expect(button).to_be_focused()
            else:
                fixture.evaluate("""({form}, cancel) => {
                    if (cancel) form.addEventListener('reset', e => e.preventDefault(), {once:true});
                    form.reset();
                }""", activation == "canceled")
            fixture.evaluate("""async ({check, tick, events}, canceled) => {
                await tick();
                if (events.join() !== 'reset') throw Error('unexpected native event sequence');
                check(canceled);
            }""", activation == "canceled")

        fixture.evaluate("""async ({host, form, draft, sample, state, tick, binding, connectControls, edit, check}) => {
            // Inner bindings own the radios individually. Only the outer one owns the group.
            const radios = [...form.querySelectorAll('[type=radio]')].map(connectControls);
            try {
                edit();
                check(true);
                form.reset();
                await tick();
                check(false);
            } finally {
                radios.forEach(radio => radio.destroy());
            }

            // A canceled reset must not publish a silent property change.
            draft.value = sample;
            form.addEventListener('reset', e => e.preventDefault(), {once:true});
            form.reset();
            await tick();
            if (draft.value !== sample || state(draft).filled) throw Error('canceled reset published');

            form.reset();
            draft.value = sample;
            draft.dispatchEvent(new Event('input', {bubbles:true}));
            await tick();
            if (draft.value !== sample || !state(draft).filled) throw Error('same-turn edit lost');

            form.reset();
            binding.destroy();
            await tick();
            if (draft.value || !state(draft).filled) throw Error('disposed binding published reset');

            host.innerHTML = `
              <form id="nested-reset">
                <fieldset><input type="checkbox" checked></fieldset>
                <input aria-label="Unbound">
              </form>
              <div><input type="checkbox" form="nested-reset" aria-label="Outside"></div>`;
            const owner = host.querySelector('form');
            const [section, box, other, outside] = owner.elements;
            // Named inputs may shadow the form's native elements collection.
            other.name = 'elements';
            const nested = connectControls(section);
            const external = connectControls(outside.parentElement);
            try {
                box.click();
                outside.click();
                if (state(box).checked || !state(outside).checked) throw Error('checkbox edits');
                owner.reset();
                await tick();
                if (!box.checked || !state(box).checked || other.dataset.gpuiId)
                    throw Error('nested reset ownership');
                if (outside.checked || state(outside).checked) throw Error('external reset');

                // Both bindings own the checkbox. Destroying one must leave the other live.
                const outer = connectControls(host);
                const id = box.dataset.gpuiId;
                try {
                    box.click();
                    owner.reset();
                } finally {
                    outer.destroy();
                }
                await tick();
                if (!state(box).checked || box.dataset.gpuiId !== id) throw Error('nested binding lost');

                box.click();
                owner.addEventListener('reset', () => {
                    box.remove();
                    box.checked = true;
                }, {once:true});
                owner.reset();
                await tick();
                if (state(box).checked) throw Error('removed control updated');

                outside.click();
                owner.reset();
                host.remove();
                await tick();
                if (outside.checked || !state(outside).checked) throw Error('detached reset published');
            } finally {
                nested.destroy();
                external.destroy();
            }
        }""")
    finally:
        fixture.evaluate("f => { f.binding.destroy(); f.host.remove(); }")
        fixture.dispose()
