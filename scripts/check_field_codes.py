"""Match field-level error codes to published form snapshots without logging drafts."""


def check_field_codes(page):
    page.evaluate("""async () => {
        const {publishFieldError} = await import("./agent.js");
        const {mountAccount} = await import("./account.js");
        const {mountSettings} = await import("./settings.js");
        const {mountInvitations} = await import("./invitations.js");
        const {mountCombobox} = await import("./combobox.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.className = "gk";
        const part = (name, parent = host) => parent.querySelector('[data-gpui-part="' + name + '"]');
        const token = crypto.randomUUID();
        const address = token + "@example.invalid";
        const tick = () => new Promise(resolve => setTimeout(resolve, 0));
        function edit(field, value) {
            field.value = value;
            field.dispatchEvent(new Event("input", {bubbles:true}));
        }
        function check(app, ...expected) {
            const errors = app.errors();
            const marked = host.querySelectorAll("[data-gpui-error]");
            if (errors.length !== expected.length || marked.length !== expected.length)
                throw Error("Field error count differs from expected validation state");
            for (const [i, [field, code]] of expected.entries()) {
                const id = field.dataset.gpuiId;
                if (!id || marked[i] !== field || !field.matches("input[data-gpui-part]") ||
                    field.dataset.gpuiError !== code || errors[i].id !== id || errors[i].code !== code ||
                    !app.inspect(id)?.invalid || !field.matches('[aria-invalid=true]') ||
                    !JSON.parse(field.dataset.gpuiState).invalid)
                    throw Error("Field error mismatch at index " + i);
            }
            for (const field of host.querySelectorAll("input[data-gpui-id]")) {
                const invalid = field.hasAttribute("data-gpui-error");
                if (field.matches("[aria-invalid=true]") !== invalid ||
                    !!JSON.parse(field.dataset.gpuiState).invalid !== invalid)
                    throw Error("Stale validation state on a form input");
            }
            if (JSON.stringify(errors).includes(token) || Array.from(host.querySelectorAll("*")).some(el =>
                Array.from(el.attributes).some(attr => attr.name.startsWith("data-gpui-") &&
                    attr.value.toLowerCase().includes(token)))) throw Error("Private input reached agent metadata");
        }
        function submit(app, form, ...expected) {
            const first = expected[0][0];
            if (first === document.activeElement) first.blur();
            let observed = false, failure;
            first.addEventListener("focus", () => {
                observed = true;
                try { check(app, ...expected); } catch (err) { failure = err; }
            }, {once:true});
            form.requestSubmit();
            if (failure) throw failure;
            if (!observed || document.activeElement !== first) throw Error("Missing first error focus");
            check(app, ...expected);
        }
        let app;
        try {
            const probe = document.createElement("input");
            let rejected = false;
            try { publishFieldError(probe, token); }
            catch (err) { rejected = err instanceof TypeError && !err.message.includes(token); }
            if (!rejected || probe.hasAttribute("data-gpui-error"))
                throw Error("Unknown field code accepted or reflected");
            app = mountAccount(host);
            for (const mode of ["login", "forgot-password"]) {
                if (mode !== "login") app.setMode(mode);
                const form = host.querySelector("form");
                const email = part("email"), password = part("password");
                const required = password ? [[password, "required"]] : [];
                check(app);
                submit(app, form, [email, "required"], ...required);
                edit(email, token);
                check(app, [email, "malformed"], ...required);
                if (password) {
                    edit(password, token);
                    check(app, [email, "malformed"]);
                }
                edit(email, address);
                check(app);
                edit(email, token);
                submit(app, form, [email, "malformed"]);
                form.reset();
                await tick();
                check(app);
            }
            app.destroy();

            let saves = 0;
            app = mountSettings(host, {onSave() { saves++; }});
            const name = part("name"), initial = name.value;
            edit(name, " ");
            check(app);
            submit(app, app.root, [name, "required"]);
            name.value = initial;
            app.root.requestSubmit();
            check(app);
            if (saves || !part("save").disabled || JSON.parse(name.dataset.gpuiState).invalid)
                throw Error("Silent restore did not clear settings error");
            edit(name, "");
            submit(app, app.root, [name, "required"]);
            edit(name, token.repeat(3));
            check(app, [name, "too-long"]);
            edit(name, token);
            check(app);
            if (JSON.parse(name.dataset.gpuiState).invalid) throw Error("Stale settings metadata");
            edit(name, "");
            submit(app, app.root, [name, "required"]);
            app.root.reset();
            check(app);
            app.destroy();

            app = mountInvitations(host);
            for (let i = 0; i < 4; ++i) part("add").click();
            const rows = [...part("list").children];
            const [owner, blank, bad, copy, last] = rows.map(row => part("email", row));
            edit(owner, address);
            edit(bad, token);
            edit(copy, address.toUpperCase());
            edit(last, address);
            check(app);
            const duplicates = [[copy, "duplicate"], [last, "duplicate"]];
            submit(app, app.root, [blank, "required"], [bad, "malformed"], ...duplicates);
            edit(blank, "one@example.invalid");
            edit(bad, "two@example.invalid");
            check(app, ...duplicates);
            edit(owner, "three@example.invalid");
            check(app, [last, "duplicate"]);
            edit(owner, address);
            check(app, ...duplicates);
            part("remove", rows[0]).click();
            check(app, [last, "duplicate"]);
            app.root.reset();
            check(app);
            app.destroy();

            const form = host.appendChild(document.createElement("form"));
            app = mountCombobox(form.appendChild(document.createElement("div")), {
                options:[{key:"one", label:"First"}], required:true
            });
            form.addEventListener("submit", event => event.preventDefault());
            const input = part("input");
            check(app);
            submit(app, form, [input, "required"]);
            edit(input, token);
            check(app);
            submit(app, form, [input, "required"]);
            app.reset();
            check(app);
            submit(app, form, [input, "required"]);
            form.reset();
            await tick();
            check(app);
        } finally {
            app?.destroy();
            host.remove();
        }
    }""")
