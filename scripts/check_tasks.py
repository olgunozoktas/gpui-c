"""Exercise the standalone task board through native controls and agent metadata."""
from uuid import uuid4

from playwright.sync_api import expect


def check_tasks(page):
    fixture = page.evaluate_handle("""async () => {
        const {mountTasks} = await import("./tasks.js");
        const host = document.body.appendChild(document.createElement("form"));
        host.id = "tasks-test";
        const events = [];
        for (const type of ["submit", "reset"]) host.addEventListener(type, e => {
            e.preventDefault();
            events.push(type);
        });
        const [left, right] = ["dark", "light"].map(mode => {
            const panel = host.appendChild(document.createElement("div"));
            panel.className = "gk";
            panel.dataset.mode = mode;
            return panel;
        });
        left.dir = "rtl";
        left.style.width = "320px";
        const tasks = Object.freeze(["one", "two", "three"].map(key =>
            Object.freeze({key, title:"Task " + key, status:"todo"})));
        const mount = () => mountTasks(left, {id:"board-left", tasks});
        const a = mount();
        const b = mountTasks(right, {id:"board-right", tasks:[]});
        return {host, left, right, a, b, events, mount, mountTasks, tasks};
    }""")
    host = page.locator("#tasks-test")
    board, other = [host.locator(":scope > div").nth(i) for i in range(2)]
    row = board.locator("li[data-task=two]")
    edit = row.locator("button[data-gpui-action=edit]")
    move = row.locator("select[data-gpui-action=move]")
    delete = row.locator("button[data-gpui-action=delete]")
    undo = board.locator("button[data-gpui-action=undo]")
    add = board.locator("section[data-column=doing] button[data-gpui-action=add]")
    field = board.locator("input")
    save = board.locator("button[data-gpui-action=save]")
    cancel = board.locator("button[data-gpui-action=cancel]")
    token = uuid4().hex
    leaks = []

    def request(req):
        if token in req.url.lower() or token.encode() in (req.post_data_buffer or b"").lower():
            leaks.append(req.resource_type)

    def console(msg):
        if token in msg.text.lower():
            leaks.append(msg.type)

    def check_controls():
        # Titles may appear as visible text only. Never return the markup on failure.
        assert host.evaluate("""(host, token) => {
            const strings = [location.href, JSON.stringify(localStorage), JSON.stringify(sessionStorage)];
            for (const el of host.querySelectorAll("*"))
                for (const attr of el.attributes) strings.push(attr.value);
            if (strings.some(text => text.toLowerCase().includes(token))) return false;
            const ids = new Set();
            for (const el of host.querySelectorAll("button, select, input")) {
                const d = el.dataset;
                if (!d.gpuiId || ids.has(d.gpuiId) || !d.gpuiComponent ||
                    !d.gpuiAction || !JSON.parse(d.gpuiActions).includes(d.gpuiAction)) return false;
                ids.add(d.gpuiId);
                const state = JSON.parse(d.gpuiState);
                if (state.disabled !== el.matches(":disabled") ||
                    (el.matches("select") && state.index !== el.selectedIndex) ||
                    (el.matches("input") && state.filled !== !!el.value) ||
                    (el.matches("button") && el.type !== "button")) return false;
            }
            return true;
        }""", token)
        assert not leaks

    def keys(column):
        return board.locator(f"section[data-column={column}] li[data-task]").evaluate_all(
            "rows => rows.map(row => row.dataset.task)")

    def invalid():
        expect(field).to_be_focused()
        assert field.evaluate("""el => {
            const ids = el.getAttribute("aria-errormessage") || el.getAttribute("aria-describedby");
            return JSON.parse(el.dataset.gpuiState).invalid === true &&
                el.getAttribute("aria-invalid") === "true" && ids?.split(" ").some(id => {
                    const error = document.getElementById(id);
                    return error?.getClientRects().length && error.textContent.trim();
                });
        }""")

    page.on("request", request)
    page.on("console", console)
    try:
        assert fixture.evaluate("""({left, a, tasks, mountTasks}) => {
            const invalid = [{tasks:null}, {tasks:[tasks[0], tasks[0]]}];
            for (const id of ["", "1a", "A", "a b", "a_b", "x".repeat(49), 3])
                invalid.push({id}, {tasks:[{...tasks[0], key:id}]});
            for (const title of ["   ", null, 1, "😀".repeat(60) + "a"])
                invalid.push({tasks:[{...tasks[0], title}]});
            invalid.push({tasks:[{...tasks[0], status:"unknown"}]});
            for (const options of invalid) {
                try { mountTasks(left, {id:"board-left", tasks, ...options}); return false; }
                catch { if (left.firstChild !== a.root) return false; }
            }
            return left.scrollWidth <= left.clientWidth;
        }""")
        assert fixture.evaluate("""({mountTasks,host}) => {
            const panel = host.appendChild(document.createElement("div"));
            panel.className = "gk";
            panel.style.width = "262px";
            panel.dir = "rtl";
            const {root, destroy} = mountTasks(panel, {id:"test-history", tasks:[
                {key:"local-1", title:"One", status:"todo"},
                {key:"two", title:"Two", status:"doing"}
            ]});
            try {
                root.style.fontSize = "28.8px";
                const click = action => root.querySelector('[data-gpui-action="'+action+'"]').click();
                click("delete");
                click("delete");
                click("add");
                const input = root.querySelector("input");
                input.value = "A".repeat(120);
                click("save");
                click("undo");
                return !root.querySelector('[data-task="local-1"]') &&
                    root.querySelector('[data-column="doing"] [data-task="two"]') &&
                    root.querySelectorAll("li").length === 2 &&
                    root.scrollWidth <= root.clientWidth && input.form === null &&
                    root.querySelector('[data-gpui-action="undo"]').disabled;
            } finally { destroy(); panel.remove(); }
        }""")
        assert fixture.evaluate("""({mountTasks,host}) => {
            const panel = host.appendChild(document.createElement("div"));
            panel.className = "gk";
            const tasks = Array.from({length:97}, (_, i) => ({
                key:"t-" + i, status:"todo", title:"Item " + i
            }));
            const {root, destroy} = mountTasks(panel, {id:"test-size", tasks});
            try {
                const list = root.querySelector("ul");
                const card = list.lastElementChild;
                const move = card.querySelector("select");
                const style = () => getComputedStyle(list.firstElementChild).contentVisibility;
                if (style() !== "auto") return false;
                for (const status of ["doing","todo"]) {
                    move.value = status;
                    move.dispatchEvent(new Event("change", {bubbles:true}));
                    if (document.activeElement !== move || card.closest("section").dataset.column !== status ||
                        style() !== (status === "todo" ? "auto" : "visible")) return false;
                }
                return list.childElementCount === 97;
            } finally { destroy(); panel.remove(); }
        }""")
        assert keys("todo") == ["one", "two", "three"]
        expect(other.locator("li[data-task]")).to_have_count(0)
        expect(other.locator("button[data-gpui-action=add]")).to_have_count(3)
        expect(edit).to_have_accessible_name("Task two")
        expect(move).to_have_accessible_name("Move")
        expect(delete).to_have_accessible_name("Delete")
        expect(move).to_have_accessible_description("Task two")
        expect(delete).to_have_accessible_description("Task two")
        check_controls()
        assert fixture.evaluate("""f => {
            const row = f.left.querySelector("li[data-task=two]");
            f.controls = [...row.querySelectorAll("button,select")].map(el => [el, el.dataset.gpuiId]);
            const del = row.querySelector("button[data-gpui-action=delete]");
            for (const attr of ["hidden", "inert"]) {
                f.left[attr] = true;
                del.click();
                f.left[attr] = false;
            }
            const parent = del.parentNode, next = del.nextSibling;
            del.remove();
            del.click();
            parent.insertBefore(del, next);
            return row.isConnected;
        }""")
        add.press("Enter")
        expect(field).to_be_focused()
        assert field.evaluate("el => el.labels.length && el.labels[0].textContent.trim().length > 0")
        expect(delete).to_be_disabled()
        expect(move).to_be_disabled()
        expect(add).to_be_disabled()
        expect(other.locator("button[data-gpui-action=add]").first).to_be_enabled()
        field.fill("   ")
        field.press("Enter")
        invalid()
        # Bypass native maxlength to verify the commit boundary too.
        field.evaluate("""el => {
            el.value = "😀".repeat(60) + "x";
            el.dispatchEvent(new Event("input", {bubbles:true}));
        }""")
        save.click()
        invalid()
        field.fill("  <em>" + token + "</em>  ")
        assert field.evaluate("el => !JSON.parse(el.dataset.gpuiState).invalid")
        check_controls()
        field.press("Enter")
        created = board.locator("section[data-column=doing] li[data-task]")
        expect(created.locator("button[data-gpui-action=edit]")).to_be_focused()
        assert created.evaluate("""(el, token) =>
            !el.querySelector("em") && el.querySelector("[data-gpui-action=edit]").textContent ===
                "<em>" + token + "</em>" """, token)
        check_controls()
        edit.press("Space")
        expect(field).to_have_value("Task two")
        field.fill(token)
        field.press("Escape")
        expect(edit).to_be_focused()
        expect(edit).to_have_text("Task two")
        add.press("Space")
        cancel.press("Enter")
        expect(add).to_be_focused()
        expect(created).to_have_count(1)
        edit.press("Enter")
        field.fill("😀" * 60)
        save.press("Enter")
        expect(edit).to_be_focused()
        expect(edit).to_have_text("😀" * 60)
        edit.press("Tab")
        expect(move).to_be_focused()
        move.press("Tab")
        expect(delete).to_be_focused()
        delete.press("Shift+Tab")
        expect(move).to_be_focused()
        for key, column in [("ArrowDown", "doing"), ("End", "done"), ("Home", "todo")]:
            move.press(key)
            expect(move).to_be_focused()
            expect(move).to_have_value(column)
            assert "two" in keys(column)
            assert board.locator("progress").evaluate("el => [el.value, el.max]") == [int(column == "done"), 4]
            assert fixture.evaluate("""f => f.controls.every(([el,id]) =>
                el.isConnected && el.dataset.gpuiId === id)""")
            check_controls()
        before = keys("todo")
        victim = board.locator(f"li[data-task={before[1]}]")
        ids = victim.evaluate("li => [...li.querySelectorAll('button,select')].map(el => el.dataset.gpuiId)")
        stale = victim.locator("button[data-gpui-action=delete]").element_handle()
        stale.press("Enter")
        expect(undo).to_be_focused()
        assert keys("todo") == [before[0], before[2]]
        undo.press("Space")
        assert stale.evaluate("el => { el.click(); return !el.isConnected; }")
        stale.dispose()
        expect(victim.locator("button[data-gpui-action=edit]")).to_be_focused()
        assert keys("todo") == before
        assert victim.evaluate("li => [...li.querySelectorAll('button,select')].map(el => el.dataset.gpuiId)") == ids
        check_controls()
        # Check publication within the event turn before observers can repair stale metadata.
        assert fixture.evaluate("""f => {
            const add = f.right.querySelector("[data-gpui-action=add]");
            const state = el => JSON.parse(el.dataset.gpuiState);
            add.click();
            const input = f.right.querySelector("input");
            if (!state(add).disabled || document.activeElement !== input) return false;
            input.value = "Example";
            input.dispatchEvent(new Event("input", {bubbles:true}));
            f.right.querySelector("[data-gpui-action=save]").click();
            const edit = f.right.querySelector("li [data-gpui-action=edit]");
            return !state(add).disabled && edit === document.activeElement &&
                !!edit.dataset.gpuiId && !state(edit).disabled;
        }""")
        edit.press("Enter")
        field.fill(token)
        assert fixture.evaluate("""f => {
            const old = f.a, input = f.left.querySelector("input");
            const save = f.left.querySelector("[data-gpui-action=save]");
            f.a = f.mount();
            old.destroy();
            save.click();
            return !input.value && !old.root.isConnected && f.a.root.isConnected;
        }""")
        assert keys("todo") == ["one", "two", "three"]
        expect(edit).to_have_text("Task two")
        expect(other.locator("li[data-task]")).to_have_count(1)
        check_controls()
        assert fixture.evaluate("""f => {
            const del = f.left.querySelector("[data-gpui-action=delete]");
            f.a.destroy();
            del.click();
            return !f.left.childElementCount && !f.events.length;
        }""")
    finally:
        page.remove_listener("request", request)
        page.remove_listener("console", console)
        fixture.evaluate("f => { f.a.destroy(); f.b.destroy(); f.host.remove(); }")
        fixture.dispose()
