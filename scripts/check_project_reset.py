"""Verify native parent form resets with both Projects rendering modes."""
from playwright.sync_api import expect


def check_project_reset(page):
    fixture = page.evaluate_handle("""async () => {
        const {mountProjects} = await import("./projects.js");
        const form = document.body.appendChild(document.createElement("form"));
        form.id = "projects-reset-test";
        form.style.cssText = "position:fixed;inset:0;z-index:99999;overflow:auto;background:white";
        form.innerHTML = '<button type="reset">Restore</button><div></div><div></div>';
        const projects = Array.from({length:9}, (_, i) => ({
            key:"p-" + i, name:(i === 8 ? "Office " : "Lab ") + (8 - i),
            status:i === 7 ? "paused" : "active"
        }));
        const mount = (host, id, pageSize) => {
            const api = mountProjects(host, {id, projects, pageSize, onOpen() {}});
            const {root} = api;
            const search = root.querySelector('[type="search"]');
            const [status, sort] = root.querySelectorAll("select");
            const entry = root.querySelector('[inputmode="numeric"]');
            const action = key => root.querySelector('[data-gpui-action="' + key + '"]');
            root.querySelector('[aria-label="List"]').click();
            root.querySelector(
                '[data-project="p-2"] [data-gpui-action="pin"]').click();
            return {api, root, search, status, sort, entry, action, host};
        };
        const browsers = [mount(form.children[1], "reset-pages", 3),
                          mount(form.children[2], "reset-full")];
        const events = [];
        for (const type of ["input", "change", "reset"])
            form.addEventListener(type, () => events.push(type));
        function edit(el, value) {
            el.value = value;
            el.dispatchEvent(new Event(el.matches("select") ? "change" : "input", {bubbles:true}));
        }
        const state = el => JSON.parse(el.dataset.gpuiState);
        function prepare() {
            for (const {search, status, sort, entry, action} of browsers) {
                edit(search, "Lab");
                edit(status, "active");
                edit(sort, "name");
                if (entry) {
                    action("next").click();
                    edit(entry, "99");
                    action("jump").click();
                }
            }
            events.length = 0;
        }
        function check({canceled=false, query="", draft="1"} = {}) {
            const keys = canceled ? [2,6,5,4,3,1,0] :
                query ? [8] : [2,0,1,3,4,5,6,7,8];
            for (const {root, search, status, sort, entry, action} of browsers) {
                const expected = entry ? (canceled ? keys.slice(3,6) : keys.slice(0,3)) : keys;
                const rows = [...root.querySelectorAll("li[data-project]:not([hidden])")];
                if (rows.map(row => row.dataset.project).join() !== expected.map(i => "p-" + i).join())
                    throw Error("wrong project order in " + root.dataset.gpuiScope);
                if (search.value !== (canceled ? "Lab" : query) ||
                    state(search).filled !== !!search.value ||
                    status.value !== (canceled ? "active" : "all") ||
                    sort.value !== (canceled ? "name" : "recent") ||
                    state(status).index !== status.selectedIndex || state(sort).index !== sort.selectedIndex)
                    throw Error("stale filter or sort metadata");
                if (!state(root.querySelector('[aria-label="List"]')).pressed || root.dataset.view !== "list" ||
                    (expected.includes(2) && !state(action("pin")).pressed))
                    throw Error("reset changed pins or view");
                if (!entry) continue;
                const number = canceled ? "2" : "1";
                const pages = query ? "1" : "3";
                if (entry.value !== (canceled ? "99" : draft) || !state(entry).filled ||
                    !!state(entry).invalid !== canceled || entry.hasAttribute("aria-describedby") !== canceled ||
                    root.dataset.page !== number || root.dataset.pages !== pages)
                    throw Error("stale page or draft state");
                for (const control of root.querySelectorAll("[data-page]")) {
                    if (control.dataset.page !== number || control.dataset.pages !== pages ||
                        state(control).disabled !== control.disabled) throw Error("stale pager metadata");
                }
            }
        }
        const tick = () => new Promise(resolve => setTimeout(resolve, 0));
        return {form, browsers, mount, prepare, edit, events, check, tick};
    }""")
    try:
        reset = page.locator('#projects-reset-test button[type="reset"]')
        for activation in ("method", "pointer", "keyboard", "canceled"):
            fixture.evaluate("""f => {
                f.prepare();
                f.check({canceled:true});
            }""")
            if activation == "method":
                fixture.evaluate("f => f.form.reset()")
            elif activation == "keyboard":
                reset.press("Enter")
            else:
                if activation == "canceled":
                    fixture.evaluate("""f => f.form.addEventListener("reset",
                        e => e.preventDefault(), {once:true})""")
                reset.click()
            fixture.evaluate("""async (f, canceled) => {
                await f.tick();
                if (f.events.join() !== "reset") throw Error("unexpected native events");
                f.check({canceled});
            }""", activation == "canceled")
            if activation == "keyboard":
                expect(reset).to_be_focused()

        fixture.evaluate("""async ({form, browsers, mount, prepare, edit, check, tick}) => {
            form.reset();
            for (const {search} of browsers) edit(search, "Office");
            await tick();
            check({query:"Office"});
            form.reset();
            await tick();
            check();

            prepare();
            form.reset();
            edit(browsers[0].entry, "3");
            await tick();
            check({draft:"3"});

            prepare();
            const old = browsers[0];
            form.reset();
            browsers[0] = mount(old.host, "reset-pages", 3);
            old.api.destroy();
            prepare();
            await tick();
            if (old.root.isConnected || old.root.dataset.page !== "2")
                throw Error("reset reached a disposed instance");
            check({canceled:true});
        }""")
    finally:
        fixture.evaluate("f => { f.browsers.forEach(b => b.api.destroy()); f.form.remove(); }")
        fixture.dispose()
