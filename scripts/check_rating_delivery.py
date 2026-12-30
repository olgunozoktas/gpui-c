"""Check native rating metadata at each event target, before the next event."""
from playwright.sync_api import expect


def check_rating_delivery(page):
    fixture = page.evaluate_handle("""async () => {
        const {mountRating} = await import("./scales.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.className = "gk";
        host.id = "rating-delivery";
        const trace = [], changes = [], failures = [];
        const app = mountRating(host, {
            scope:"delivery", value:2, onChange({value}) {
                changes.push(value);
                inspect("callback");
                // Re-enter through the public API while the native change is still dispatching.
                if (value === 5 && !app.select(radios[0].dataset.gpuiId))
                    failures.push("reentrant selection rejected");
            }
        });
        const query = app.root.querySelectorAll;
        let scans = 0;
        app.root.querySelectorAll = function(selector) {
            scans++;
            return query.call(this, selector);
        };
        const group = app.root.querySelector('[role="radiogroup"]');
        const radios = [...group.querySelectorAll("input")];
        const ids = radios.map(el => el.dataset.gpuiId);
        function inspect(stage) {
            const selected = radios.findIndex(el => el.checked);
            const state = el => JSON.parse(el.dataset.gpuiState || "{}");
            if (selected < 0 || state(group).index !== selected)
                failures.push(stage + ": group index");
            for (const el of [group, ...radios]) {
                const meta = state(el);
                if (meta.disabled !== el.matches(":disabled,[aria-disabled=true]") ||
                    !!meta.invalid !== el.matches("[aria-invalid=true]"))
                    failures.push(stage + ": availability or invalid state on " + el.dataset.gpuiId);
            }
            radios.forEach((el, i) => {
                if (state(el).checked !== (i === selected) || el.checked !== (i === selected) ||
                    el.dataset.gpuiId !== ids[i] || el.dataset.gpuiAction !== "select")
                    failures.push(stage + ": choice " + (i + 1));
            });
        }
        let mutate = true;
        for (const el of radios) {
            for (const type of ["click", "input", "change"]) {
                el.addEventListener(type, event => {
                    if (!event.isTrusted || event.eventPhase !== Event.AT_TARGET)
                        failures.push("unexpected event origin");
                    trace.push(type + el.value);
                    inspect(type);
                    if (mutate && el === radios[2]) {
                        // The selection stays unchanged across this sequence but the
                        // group, selected radio and a sibling all receive new state.
                        if (type === "click") {
                            radios[0].disabled = true;
                            group.setAttribute("aria-invalid", "true");
                        } else if (type === "input") {
                            mutate = false;
                            radios[0].disabled = false;
                            group.removeAttribute("aria-invalid");
                            el.setAttribute("aria-invalid", "true");
                        }
                    }
                    if (type === "click" && el === radios[1]) event.preventDefault();
                });
            }
        }
        async function verify(value, events, callbacks) {
            // A canceled native click rolls preactivation back after target listeners.
            await new Promise(resolve => setTimeout(resolve, 0));
            inspect("settled");
            if (failures.length) throw Error(failures.join(", "));
            if (events.join() !== trace.join()) throw Error("Unexpected rating events: " + trace);
            if (callbacks.join() !== changes.join()) throw Error("Unexpected rating callbacks: " + changes);
            if (!radios[value - 1].checked || JSON.parse(app.root.dataset.gpuiState).value !== value ||
                app.root.querySelector("output").value !== value + " / 5")
                throw Error("Final rating differs from selection");
            trace.length = changes.length = 0;
        }
        function extend() {
            const button = app.root.appendChild(document.createElement("button"));
            button.textContent = "Reset";
            radios[3].addEventListener("click", () => { button.disabled = true; });
            radios[3].addEventListener("change", () => {
                if (!JSON.parse(button.dataset.gpuiState || "{}").disabled)
                    failures.push("sibling disabled state is stale");
            });
        }
        return {host, app, verify, extend, scans:() => scans};
    }""")

    def verify(value, events, callbacks):
        fixture.evaluate("({verify}, args) => verify(...args)", [value, events, callbacks])

    try:
        radios = page.locator("#rating-delivery").get_by_role("radio")
        expect(radios).to_have_count(5)
        radios.nth(2).click()
        verify(3, ["click3", "input3", "change3"], [3])
        assert fixture.evaluate("({scans}) => scans()") == 1
        radios.nth(2).click()
        verify(3, ["click3"], [])
        expect(radios.nth(2)).to_be_focused()
        page.keyboard.press("ArrowRight")
        expect(radios.nth(3)).to_be_focused()
        verify(4, ["click4", "input4", "change4"], [4])
        assert fixture.evaluate("({scans}) => scans()") == 1, "Unchanged card rescanned"
        radios.nth(1).click()
        verify(4, ["click2"], [])
        radios.nth(4).click()
        verify(1, ["click5", "input5", "change5"], [5, 1])
        before = fixture.evaluate("({scans}) => scans()")
        fixture.evaluate("({extend}) => extend()")
        radios.nth(3).click()
        verify(4, ["click4", "input4", "change4"], [4])
        assert fixture.evaluate("({scans}) => scans()") == before + 1
    finally:
        fixture.evaluate("({host,app}) => { app.destroy(); host.remove(); }")
        fixture.dispose()
