"""Check account inspection across DOM moves and reentrant view replacement."""


def check_account_identity(page):
    page.evaluate("""async () => {
        const {mountAccount} = await import("./account.js");
        const host = document.body.appendChild(document.createElement("div"));
        const shadow = host.attachShadow({mode:"open"});
        const attempts = [];
        const app = mountAccount(shadow, {onSignIn:(_, {signal}) =>
            new Promise(resolve => attempts.push({signal, resolve}))});
        const other = mountAccount(shadow);
        const part = (key, root = app.root) => root.querySelector('[data-gpui-part="' + key + '"]');
        const id = el => el.dataset.gpuiId;
        const full = {bounds:true, colors:true};
        function missing(...ids) {
            for (const key of ids)
                if (app.inspect(key) !== null || app.inspect(key, full) !== null)
                    throw Error("Unavailable account control returned");
        }
        function submit() {
            part("email").value = "sample@example.invalid";
            part("password").value = "offline sample";
            app.root.querySelector("form").requestSubmit();
            return attempts.at(-1);
        }
        try {
            const email = part("email"), form = email.form, entry = email.parentNode;
            const key = id(email), reveal = id(part("reveal"));
            const login = [...form.querySelectorAll("input,button")].map(id);
            missing(null, undefined, 0, {}, [key], email.id, id(form), id(app.root), id(part("email", other.root)));
            const external = other.root.querySelector("form");
            external.id = "other-account";
            for (const control of [email, part("submit")]) {
                for (const owner of ["absent-account", external.id]) {
                    control.setAttribute("form", owner);
                    missing(id(control));
                }
                control.removeAttribute("form");
                if (!app.inspect(id(control))) throw Error("Restored form owner unavailable");
            }
            const clone = email.cloneNode(true);
            email.replaceWith(clone);
            missing(key);
            clone.replaceWith(email);
            email.dataset.gpuiAction = "focus";
            missing(key);
            email.dataset.gpuiAction = "set";
            email.dataset.gpuiId = key + "-changed";
            missing(key, id(email));
            email.dataset.gpuiId = key;
            for (const owner of [form, app.root]) {
                const original = id(owner);
                owner.dataset.gpuiId = original + "-changed";
                missing(...login);
                owner.dataset.gpuiId = original;
            }
            form.append(email);
            missing(key);
            entry.append(email);
            const field = entry.parentNode;
            app.root.append(entry);
            missing(key);
            field.append(entry);
            document.body.append(app.root);
            missing(...login);
            shadow.append(app.root);
            host.inert = true;
            missing(...login);
            host.inert = false;
            host.setAttribute("aria-disabled", "true");
            if (!app.inspect(key)?.disabled) throw Error("Shadow host disabled state ignored");
            host.removeAttribute("aria-disabled");
            const dialog = document.body.appendChild(document.createElement("dialog"));
            try {
                dialog.showModal();
                missing(...login);
                dialog.append(host);
                email.focus();
                if (!app.inspect(key)?.focused) throw Error("Shadow focus inside modal lost");
            } finally {
                document.body.append(host);
                dialog.remove();
            }

            const first = submit();
            let retired, recovery;
            first.signal.addEventListener("abort", () => {
                retired = app.inspect(key);
                recovery = id(part("back"));
                if (app.inspect(recovery)?.phase === "idle") app.setMode("login");
            });
            app.setMode("forgot-password");
            if (retired !== null || part("email") === email || id(part("email")) !== key)
                throw Error("Wrong account view during abort");
            missing(recovery);
            // Reinsert stale controls first, with the same IDs but still disabled.
            part("email").form.before(form);
            first.resolve();
            await Promise.resolve();
            const current = app.inspect(key);
            if (!current?.focused || current.disabled || current.phase !== "idle" || app.inspect(reveal)?.pressed !== false)
                throw Error("Replaced account form shadowed the active view");
            form.remove();

            const second = submit();
            let duringDestroy;
            second.signal.addEventListener("abort", () => {
                shadow.append(app.root);
                duringDestroy = app.inspect(key);
                app.setMode("forgot-password");
            });
            app.destroy();
            if (duringDestroy !== null) throw Error("Account inspection survived destroy");
            second.resolve();
            await Promise.resolve();
            missing(...login, recovery);
        } finally {
            app.destroy();
            other.destroy();
            host.remove();
        }
    }""")
