"""Verify private-safe task title errors through editing and teardown."""


def check_task_errors(page):
    page.evaluate("""async () => {
        const {mountTasks} = await import("./tasks.js");
        const host = document.body.appendChild(document.createElement("fieldset"));
        host.className = "gk";
        const mount = () => mountTasks(host, {id:"sprint", pageSize:1});
        const id = "sprint:set";
        const app = mount();
        const control = key => host.querySelector('[data-gpui-id="sprint:' + key + '"]');
        const input = control("set"), save = control("save"), add = control("add:todo");
        const alert = host.querySelector('[role="alert"]');
        function exact(errors, code) {
            const count = code ? 1 : 0;
            if (!Array.isArray(errors) || errors.length !== count || Reflect.ownKeys(errors).length !== count + 1)
                throw Error("Unexpected task error list");
            const item = errors[0];
            if (code && (!item || Object.getPrototypeOf(item) !== Object.prototype ||
                Reflect.ownKeys(item).length !== 2 || item.id !== id || item.code !== code))
                throw Error("Incorrect public task error fields");
        }
        function unavailable(board = app) {
            exact(board.errors());
            if (board.inspect(id) !== null) throw Error("Unavailable task input exposed");
        }
        function snapshot() {
            return {errors:app.errors(), info:app.inspect(id), state:JSON.parse(input.dataset.gpuiState)};
        }
        function check(code, {errors, info, state} = snapshot()) {
            exact(errors, code);
            const invalid = !!code;
            if (input.dataset.gpuiError !== (code || undefined)) throw Error("Wrong title error attribute");
            if (!info?.focused || document.activeElement !== input || info.invalid !== invalid ||
                (state.invalid ?? false) !== invalid || info.disabled || state.disabled ||
                Reflect.ownKeys(state).some(key => !["disabled", "filled", "invalid"].includes(key)) ||
                Reflect.ownKeys(info).some(key => !["id", "action", "disabled", "focused", "invalid"].includes(key)))
                throw Error("Incorrect task focus or public validation metadata");
            if (invalid ? (alert.hidden || !alert.textContent.trim() || !alert.id ||
                input.getAttribute("aria-invalid") !== "true" ||
                input.getAttribute("aria-describedby") !== alert.id) :
                (!alert.hidden || input.hasAttribute("aria-describedby") || input.matches('[aria-invalid=true]')))
                throw Error("Incorrect task error announcement");
        }
        function edit(value) {
            input.value = value;
            input.dispatchEvent(new Event("input", {bubbles:true}));
            if (input.value !== value) throw Error("Validation changed the task draft");
        }
        function press(key) {
            const event = new KeyboardEvent("keydown", {key, bubbles:true, cancelable:true});
            if (input.dispatchEvent(event)) throw Error("Unhandled task editor key");
        }
        const token = crypto.randomUUID();
        const limit = token + "🙂".repeat(42); // 120 UTF-16 units before outer whitespace.
        try {
            unavailable();
            add.click();
            edit(limit + "x");
            check();
            edit("");
            save.focus();
            let atFocus;
            input.addEventListener("focus", () => { atFocus = snapshot(); }, {once:true});
            save.click();
            if (!atFocus) throw Error("Failed Save did not return focus");
            check("required", atFocus);
            input.value = " ";
            save.click();
            if (!snapshot().state.filled) throw Error("Stale filled after retry");
            edit("   ");
            check("required");
            edit(limit + "x");
            check("too-long");
            exact(atFocus.errors, "required");
            if ([app.root, ...host.querySelectorAll("*")].some(el =>
                Array.from(el.attributes).some(attr => attr.value.includes(token))) ||
                alert.textContent.includes(token)) throw Error("Task draft exposed in public attributes or alert");

            // Published errors must not re-read editable text.
            Object.defineProperty(input, "value", {configurable:true,
                get() { throw Error("Task lookup read private input"); }});
            try { check("too-long"); }
            finally { delete input.value; }
            edit("  " + limit + "  ");
            check();
            press("Enter");
            unavailable();
            const title = control("edit:local-1");
            if (!title || title.textContent !== limit || document.activeElement !== title || input.value)
                throw Error("Corrected task was not saved or focused");

            title.click();
            edit(limit + "x");
            check();
            press("Enter");
            check("too-long");
            edit(" ");
            check("required");
            press("Escape");
            unavailable();
            if (document.activeElement !== title || title.textContent !== limit || input.value)
                throw Error("Escape failed to restore the task");

            add.click();
            check();
            press("Enter");
            check("required");
            host.disabled = true;
            exact(app.errors(), "required");
            if (!app.inspect(id)?.disabled || !app.inspect(id)?.invalid)
                throw Error("Disabled task lost its published validation state");
            host.disabled = false;
            for (const key of ["hidden", "inert"]) {
                host[key] = true;
                unavailable();
                host[key] = false;
            }
            const clone = input.cloneNode(true);
            input.replaceWith(clone);
            unavailable();
            clone.replaceWith(input);
            exact(app.errors(), "required");
            control("cancel").click();
            unavailable();
            if (document.activeElement !== add) throw Error("Task cancel lost caller focus");

            add.click();
            press("Enter");
            check("required");
            const replacement = mount();
            try {
                unavailable();
                unavailable(replacement);
                control("add:todo").click();
                control("save").click();
                exact(replacement.errors(), "required");
            } finally { replacement.destroy(); }
            unavailable(replacement);
        } finally {
            app.destroy();
            host.remove();
        }
    }""")
