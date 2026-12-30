"""Check keyboard and agent rating changes, ownership and native resets."""
from playwright.sync_api import expect


def check_rating(page):
    fixture = page.evaluate_handle("""async () => {
        const {mountRating} = await import("./scales.js");
        const area = document.body.appendChild(document.createElement("div"));
        area.id = "rating-test";
        area.className = "gk";
        const first = area.appendChild(document.createElement("form"));
        const second = area.appendChild(document.createElement("form"));
        const host = document.createElement("fieldset");
        const changes = [];
        const app = mountRating(host, {scope:"test-rating", label:"Service", value:2,
            onChange:({value}) => changes.push(value)});
        first.append(host);
        const other = mountRating(first, {scope:"other-rating", value:4});
        const group = app.root.querySelector('[role="radiogroup"]');
        const radios = [...group.querySelectorAll("input")];
        const ids = radios.map(el => el.dataset.gpuiId);
        const tick = () => new Promise(resolve => setTimeout(resolve, 0));
        const state = el => JSON.parse(el.dataset.gpuiState);
        function check(ok, message) {
            if (!ok) throw Error("Rating: " + message);
        }
        function verify(value, expected) {
            check(changes.join() === expected.join(), "wrong callbacks " + changes);
            check(state(app.root).value === value && state(group).index === value - 1 &&
                app.root.querySelector("output").value === value + " / 5", "stale group or output");
            check(state(other.root).value === 4, "selection crossed mounts");
            radios.forEach((el, i) => {
                const id = ids[i], checked = i + 1 === value;
                const info = app.inspect(id, {bounds:true, colors:true});
                const rect = el.getBoundingClientRect(), style = getComputedStyle(el);
                check(el.dataset.gpuiId === id && el.checked === checked && state(el).checked === checked &&
                    info?.id === id && info.action === "select" && info.value === i + 1 &&
                    info.checked === checked && info.focused === (document.activeElement === el) &&
                    info.disabled === el.matches(":disabled"), "invalid radio state " + i);
                check(["x","y","width","height"].every(k => info.bounds[k] === rect[k]) &&
                    info.colors.color === style.color && info.colors.backgroundColor === style.backgroundColor,
                    "radio geometry or colors differ");
            });
        }
        return {area, first, second, host, app, other, radios, ids, tick, check, verify, changes};
    }""")
    try:
        group = page.locator("#rating-test").get_by_role("radiogroup", name="Service")
        radios = group.get_by_role("radio")
        expect(radios).to_have_count(5)
        fixture.evaluate("""({verify, ids, check}) => {
            check(new Set(ids).size === 5 && ids.every(Boolean), "missing or duplicate IDs");
            verify(2, []);
        }""")
        radios.nth(1).focus()
        page.keyboard.press("ArrowRight")
        expect(radios.nth(2)).to_be_checked()
        expect(radios.nth(2)).to_be_focused()
        fixture.evaluate("({verify}) => verify(3, [3])")
        page.keyboard.press("ArrowLeft")
        expect(radios.nth(1)).to_be_focused()
        fixture.evaluate("""async ({app,other,host,first,second,radios,ids,tick,check,verify,changes}) => {
            verify(2, [3,2]);
            function reject(id) {
                check(app.inspect(id) === null && app.select(id) === false, "accepted unavailable radio");
            }
            for (const id of [null, undefined, 0, {}, [ids[0]], "", "missing",
                              other.root.querySelector("input").dataset.gpuiId]) reject(id);
            check(app.select(ids[4]) === true, "agent selection failed");
            verify(5, [3,2,5]);
            check(app.select(ids[4]) === true, "unchanged selection was rejected");
            verify(5, [3,2,5]);

            const candidate = radios[0];
            candidate.addEventListener("click", event => event.preventDefault(), {once:true});
            candidate.click();
            await tick();
            verify(5, [3,2,5]);
            first.addEventListener("reset", () => second.append(host), {once:true});
            first.reset();
            await tick();
            verify(5, [3,2,5]);
            first.append(host);
            for (const node of [candidate, host]) {
                node.disabled = true;
                check(app.inspect(ids[0])?.disabled && app.select(ids[0]) === false,
                    "disabled radio was actionable");
                node.disabled = false;
            }
            for (const key of ["hidden", "inert"]) {
                host[key] = true;
                reject(ids[0]);
                candidate.click();
                host[key] = false;
                await tick();
                verify(5, [3,2,5]);
            }
            // A split native radio group can otherwise retain two checked choices.
            candidate.setAttribute("form", "missing-rating-form");
            reject(ids[0]);
            candidate.removeAttribute("form");
            const clone = candidate.cloneNode(true);
            candidate.replaceWith(clone);
            reject(ids[0]);
            clone.replaceWith(candidate);
            candidate.dataset.gpuiId = "replacement";
            reject(ids[0]);
            candidate.dataset.gpuiId = ids[0];
            verify(5, [3,2,5]);

            second.append(host);
            check(radios.every(el => el.form === second), "owner did not change");
            first.reset();
            await tick();
            verify(5, [3,2,5]);
            second.addEventListener("reset", e => e.preventDefault(), {once:true});
            second.reset();
            await tick();
            verify(5, [3,2,5]);
            second.reset();
            await tick();
            verify(2, [3,2,5]);

            check(app.select(ids[3]), "selection after native reset failed");
            second.reset();
            // Re-select the pre-reset choice before deferred reset work runs.
            check(app.select(ids[3]), "immediate selection after reset failed");
            verify(4, [3,2,5,4,4]);
            await tick();
            verify(4, [3,2,5,4,4]);
            second.reset();
            first.append(host);
            await tick();
            verify(2, [3,2,5,4,4]);

            app.select(ids[0]);
            first.reset();
            app.destroy();
            const snapshot = app.root.dataset.gpuiState, count = changes.length;
            reject(ids[0]);
            candidate.click();
            await tick();
            check(!app.root.isConnected && changes.length === count && app.root.dataset.gpuiState === snapshot,
                "stale event or reset callback after teardown");
        }""")
    finally:
        fixture.evaluate("({area, app, other}) => { app.destroy(); other.destroy(); area.remove(); }")
        fixture.dispose()
