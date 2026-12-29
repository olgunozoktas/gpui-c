"""Exercise independent task pages, focus and live controls through the public kit."""
from uuid import uuid4

from playwright.sync_api import expect


def check_task_pages(page):
    fixture = page.evaluate_handle("""async () => {
        const {mountTasks} = await import("./tasks.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.id = "task-pages-test";
        const [left, right] = ["dark", "light"].map(mode => {
            const panel = host.appendChild(document.createElement("div"));
            panel.className = "gk";
            panel.dataset.mode = mode;
            return panel;
        });
        left.style.width = "320px";
        left.dir = "rtl";
        const tasks = Array.from("abcdefghi", (key, i) => Object.freeze({
            key, title:"Item " + key, status:i < 5 ? "todo" : "doing"
        }));
        const mount = pageSize => mountTasks(left, {id:"paged-tasks", tasks, pageSize});
        const a = mount(2);
        a.root.style.fontSize = "28.8px";
        const b = mountTasks(right, {id:"single-tasks", tasks, pageSize:1});
        const stale = left.querySelector("li");
        const badFocus = [];
        host.addEventListener("focusin", ({target}) => {
            const d = target.dataset;
            if (!d.gpuiId || !d.gpuiState || JSON.parse(d.gpuiState).disabled)
                badFocus.push(target.tagName);
        });
        return {host, left, right, mount, a, b, stale, badFocus};
    }""")
    host = page.locator("#task-pages-test")
    board = host.locator("[data-gpui-scope=paged-tasks]")
    other = host.locator("[data-gpui-scope=single-tasks]")
    todo, doing, done = [board.locator(f"section[data-column={s}]") for s in ("todo", "doing", "done")]
    field = board.locator("input")
    token = uuid4().hex
    ids = {}

    def action(scope, name):
        return scope.locator(f"[data-gpui-action={name}]")

    def card(key):
        return board.locator(f"li[data-task={key}]")

    def check(lane, number, count, keys):
        pages = (count + 1) // 2
        assert lane.locator("li").evaluate_all("rows => rows.map(el => el.dataset.task)") == list(keys)
        assert lane.locator(":scope > div span").first.text_content() == str(count)
        assert lane.evaluate("""(lane, [number, pages]) => {
            const bounds = el => el.dataset.page === String(number) && el.dataset.pages === String(pages);
            if (!bounds(lane) || lane.scrollWidth > lane.clientWidth) return false;
            for (const [name, disabled] of [["previous", number <= 1], ["next", number >= pages]]) {
                const el = lane.querySelector('button[data-gpui-action="' + name + '"]');
                if (!el || !bounds(el) || el.matches(":disabled") !== disabled) return false;
                const {width, height} = el.getBoundingClientRect();
                if (pages > 1 ? width < 44 || height < 44 : width || height) return false;
            }
            return true;
        }""", [number, pages])
        assert host.evaluate("""(host, token) => {
            const ids = new Set();
            for (const el of host.querySelectorAll("*")) {
                if ([...el.attributes].some(a => a.value.includes(token))) return false;
                if (!el.matches("button,select,input")) continue;
                const d = el.dataset;
                if (!d.gpuiId || ids.has(d.gpuiId) || !d.gpuiComponent ||
                    !JSON.parse(d.gpuiActions).includes(d.gpuiAction)) return false;
                ids.add(d.gpuiId);
                const state = JSON.parse(d.gpuiState);
                if (state.disabled !== el.matches(":disabled") ||
                    (el.matches("select") && state.index !== el.selectedIndex)) return false;
            }
            return true;
        }""", token)
        controls = lane.evaluate("""lane => [...lane.querySelectorAll("button,select")].map(el =>
            [el.closest("li")?.dataset.task || lane.dataset.column, el.dataset.gpuiAction, el.dataset.gpuiId])""")
        for key, name, identifier in controls:
            assert ids.setdefault((key, name), identifier) == identifier

    def step(lane, direction, key="Enter"):
        action(lane, direction).press(key)
        expect(action(lane, "edit").first).to_be_focused()

    def totals(completed, size):
        assert board.locator("progress").evaluate("el => [el.value, el.max]") == [completed, size]

    try:
        assert fixture.evaluate("""({mount, a, left}) => {
            for (const size of [null, 0, -1, 1.1, NaN, Infinity, "2", true, 2 ** 53]) {
                try { mount(size); return false; }
                catch { if (left.firstChild !== a.root) return false; }
            }
            const next = left.querySelector("[data-column=todo] [data-gpui-action=next]");
            for (const attr of ["hidden", "inert"]) {
                left[attr] = true;
                next.click();
                left[attr] = false;
            }
            const parent = next.parentElement, sibling = next.nextSibling;
            next.remove();
            next.click();
            parent.insertBefore(next, sibling);
            return left.scrollWidth <= left.clientWidth;
        }""")
        check(todo, 1, 5, "ab")
        check(doing, 1, 4, "fg")
        check(done, 0, 0, "")
        totals(0, 9)
        for direction in ("previous", "next"):
            expect(action(todo, direction)).not_to_have_accessible_name("")
        step(todo, "next")
        check(todo, 2, 5, "cd")
        assert fixture.evaluate("""({stale}) => {
            stale.querySelector("[data-gpui-action=delete]").click();
            return !stale.isConnected;
        }""")
        step(doing, "next", "Space")
        check(doing, 2, 4, "hi")
        step(todo, "previous")
        check(todo, 1, 5, "ab")
        check(doing, 2, 4, "hi")

        # Reattaching a discarded card must not authorize its old controls.
        assert fixture.evaluate("""({left, stale}) => {
            const list = left.querySelector("[data-column=todo] ul");
            list.append(stale);
            stale.querySelector("[data-gpui-action=delete]").click();
            const ignored = list.contains(stale);
            stale.remove();
            return ignored;
        }""")
        # The following task is on a different page at deletion time.
        action(card("b"), "delete").press("Enter")
        undo = action(board, "undo")
        expect(undo).to_be_focused()
        check(todo, 1, 4, "ac")
        step(todo, "next")
        check(todo, 2, 4, "de")
        undo.press("Space")
        expect(action(card("b"), "edit")).to_be_focused()
        check(todo, 1, 5, "ab")
        step(todo, "next")
        step(todo, "next")
        check(todo, 3, 5, "e")

        # Move the last card into a full destination and then an empty one.
        move = action(card("e"), "move").element_handle()
        for key in ("ArrowDown", "End"):
            move.press(key)
            assert move.evaluate("el => el === document.activeElement")
            check(todo, 2, 4, "cd")
            if key == "ArrowDown":
                check(doing, 3, 5, "e")
            else:
                check(doing, 2, 4, "hi")
                check(done, 1, 1, "e")
        move.dispose()
        totals(1, 9)
        action(card("e"), "delete").press("Enter")
        expect(undo).to_be_focused()
        check(done, 0, 0, "")
        totals(0, 8)

        step(todo, "previous")
        action(todo, "add").press("Enter")
        field.fill(token)
        assert board.evaluate("""root => {
            const controls = [...root.querySelectorAll("fieldset button,fieldset select")];
            if (!controls.length || !controls.every(el => el.matches(":disabled") &&
                JSON.parse(el.dataset.gpuiState).disabled)) return false;
            root.querySelector("[data-column=todo] [data-gpui-action=next]").dispatchEvent(
                new MouseEvent("click", {bubbles:true}));
            return root.querySelector("[data-column=todo]").dataset.page === "1";
        }""")
        step(other.locator("[data-column=todo]"), "next")
        assert field.evaluate("(el, token) => el.value === token", token)
        field.press("Enter")
        created = todo.locator("li").last.get_attribute("data-task")
        expect(action(card(created), "edit")).to_be_focused()
        check(todo, 3, 5, [created])
        check(doing, 2, 4, "hi")
        totals(0, 9)
        action(card(created), "delete").press("Space")
        expect(undo).to_be_focused()
        check(todo, 2, 4, "cd")
        step(todo, "previous")
        undo.press("Enter")
        expect(action(card(created), "edit")).to_be_focused()
        check(todo, 3, 5, [created])
        step(todo, "previous")
        step(todo, "next")
        assert action(card(created), "edit").evaluate("(el, token) => el.textContent === token", token)
        # A successor that left the column no longer anchors the restoration.
        action(card("h"), "delete").press("Enter")
        action(card("i"), "move").press("End")
        check(doing, 1, 2, "fg")
        undo.press("Enter")
        expect(action(card("h"), "edit")).to_be_focused()
        check(doing, 2, 3, "h")
        check(done, 1, 1, "i")
        totals(1, 9)
        expect(other.locator("li[data-task=b]")).to_have_count(1)
        assert fixture.evaluate("""f => {
            const old = f.a;
            const previous = old.root.querySelector("[data-column=todo] [data-gpui-action=previous]");
            f.a = f.mount(Number.MAX_SAFE_INTEGER);
            old.destroy();
            previous.click();
            if (f.left.querySelectorAll("li").length !== 9 || old.root.isConnected) return false;
            f.a = f.mount(1);
            const next = f.left.querySelector("[data-column=todo] [data-gpui-action=next]");
            f.a.destroy();
            next.click();
            return !f.badFocus.length && !f.left.childElementCount && f.b.root.isConnected;
        }""")
    finally:
        fixture.evaluate("f => { f.a.destroy(); f.b.destroy(); f.host.remove(); }")
        fixture.dispose()
