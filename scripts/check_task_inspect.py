"""Check task inspection synchronously through editing and lane changes."""


def check_task_inspect(page):
    page.evaluate("""async () => {
        const {mountTasks} = await import("./tasks.js");
        const host = document.body.appendChild(document.createElement("fieldset"));
        host.className = "gk";
        const tasks = Array.from("abcd", key => ({
            key, title:"Private title " + key, status:key === "d" ? "done" : "todo"
        }));
        const mount = pageSize => mountTasks(host, {id:"sprint", tasks, pageSize});
        let app = mount(2);
        const full = {bounds:true, colors:true};
        const control = key => app.root.querySelector('[data-gpui-id="sprint:' + key + '"]');
        function missing(...keys) {
            for (const key of keys) {
                const id = "sprint:" + key;
                if (app.inspect(id) !== null || app.inspect(id, full) !== null)
                    throw Error("Unavailable task control returned for " + key);
            }
        }
        // Check the entire allowlist without printing a title or draft on failure.
        function exact(actual, expected, path) {
            if (typeof expected !== "object") {
                if (actual !== expected) throw Error("Wrong task inspection state at " + path);
            } else {
                if (!actual || Object.getPrototypeOf(actual) !== Object.prototype ||
                    Reflect.ownKeys(actual).length !== Object.keys(expected).length)
                    throw Error("Unexpected task inspection fields at " + path);
                for (const [key, value] of Object.entries(expected)) exact(actual[key], value, path + "." + key);
            }
        }
        function check(el, options) {
            const id = el.dataset.gpuiId;
            const expected = {
                id, action:el.dataset.gpuiAction, disabled:el.matches(":disabled"),
                focused:el.getRootNode().activeElement === el
            };
            if (el.matches("input")) expected.invalid = el.ariaInvalid === "true";
            if (el.matches("select")) expected.index = el.selectedIndex;
            if (options?.bounds) {
                const {x,y,width,height} = el.getBoundingClientRect();
                expected.bounds = {x,y,width,height};
            }
            if (options?.colors) {
                const {color,backgroundColor} = getComputedStyle(el);
                expected.colors = {color,backgroundColor};
            }
            const snapshot = app.inspect(id, options);
            exact(snapshot, expected, id);
            return snapshot;
        }
        try {
            for (const id of [null, undefined, 0, {}, ["sprint:edit:a"], "edit:a", "other:edit:a"])
                if (app.inspect(id) !== null) throw Error("Invalid task ID accepted");
            missing("edit", "edit:a:b", "edit:a]", "set", "cancel", "save", "undo",
                    "edit:c", "delete:c", "move:c", "next:done", "previous:doing");
            const first = control("edit:a");
            check(first, full);
            const rect = Element.prototype.getBoundingClientRect;
            const style = window.getComputedStyle;
            try {
                Element.prototype.getBoundingClientRect = window.getComputedStyle = () => {
                    throw Error("Unexpected layout or style read during task inspection");
                };
                check(first);
                check(control("move:a"));
                check(control("previous:todo"));
            } finally {
                Element.prototype.getBoundingClientRect = rect;
                window.getComputedStyle = style;
            }
            check(control("add:doing"));
            first.click();
            const input = control("set");
            input.value = "Private draft";
            input.dispatchEvent(new Event("input", {bubbles:true}));
            if (!check(input, full).focused || !check(first).disabled)
                throw Error("Incorrect editor focus or board lock");
            for (const key of ["save", "cancel", "move:a", "next:todo"]) check(control(key));
            control("cancel").click();
            missing("set", "save", "cancel");
            check(first);

            const row = first.closest("li");
            const list = row.parentNode;
            list.append(row);
            missing("edit:a", "move:a", "delete:a");
            list.prepend(row);
            control("next:todo").click();
            list.append(row);
            missing("edit:a", "move:a", "delete:a");
            row.remove();
            check(control("edit:c"), {bounds:true});
            check(control("next:todo"));
            control("previous:todo").click();
            const current = control("edit:a");
            current.closest("li").after(row);
            first.style.backgroundColor = "rgb(90, 80, 70)";
            first.focus();
            check(current, full);
            row.remove();

            const move = control("move:a");
            const before = check(move);
            move.value = "done";
            move.dispatchEvent(new Event("change", {bubbles:true}));
            move.style.color = "rgb(11, 22, 33)";
            const after = check(move, {colors:true});
            if (before.index !== 0 || after.index !== 2 || !after.focused)
                throw Error("Task movement snapshot mismatch");
            missing("next:todo");
            check(control("edit:c"));
            const deleted = move.closest("li");
            const destination = deleted.parentNode;
            control("delete:a").click();
            destination.append(deleted);
            missing("edit:a", "delete:a", "move:a");
            deleted.remove();
            check(control("undo"), full);
            control("undo").click();
            missing("undo");
            const restored = control("edit:a");
            if (restored === current || !check(restored, full).focused)
                throw Error("Restored task did not receive focus");
            check(control("move:a"));

            const modal = document.body.appendChild(document.createElement("dialog"));
            try {
                modal.showModal();
                missing("edit:a", "add:todo");
            } finally { modal.remove(); }
            const old = app;
            app = mount();
            if (old.inspect("sprint:edit:a") !== null || old.inspect("sprint:add:done", full) !== null)
                throw Error("Expired task board inspected a replacement");
            missing("next:todo");
            host.disabled = true;
            check(control("move:a"));
            host.disabled = false;
            check(control("edit:a"), full);
            app.destroy();
            missing("edit:a", "add:done");

            const box = host.appendChild(document.createElement("div"));
            app = mountTasks(box.attachShadow({mode:"open"}), {id:"sprint", tasks});
            control("edit:a").focus();
            if (!check(control("edit:a")).focused) throw Error("Shadow task focus lost");
            box.inert = true;
            missing("edit:a");
            box.inert = false;
            host.hidden = true;
            missing("add:todo");
        } finally {
            app.destroy();
            host.remove();
        }
    }""")
