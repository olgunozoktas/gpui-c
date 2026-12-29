"""Check synchronous, content-free inspection of login and recovery controls."""


def check_account_inspect(page):
    page.evaluate("""async () => {
        const {mountAccount} = await import("./account.js");
        // Never include snapshot values, callback data or unexpected keys in failures.
        function exact(actual, expected, path) {
            if (typeof expected !== "object") {
                if (actual !== expected) throw Error("Wrong account state at " + path);
                return;
            }
            if (!actual || Object.getPrototypeOf(actual) !== Object.prototype ||
                Reflect.ownKeys(actual).length !== Object.keys(expected).length)
                throw Error("Unexpected account fields at " + path);
            for (const [key, value] of Object.entries(expected)) {
                const field = Object.getOwnPropertyDescriptor(actual, key);
                if (!field?.enumerable) throw Error("Missing account field at " + path);
                exact(field.value, value, path + "." + key);
            }
        }
        for (const mode of ["login", "forgot-password"]) {
            const host = document.body.appendChild(document.createElement("fieldset"));
            host.className = "gk";
            let resolve, reject, pending;
            function submit() {
                pending = app.inspect(email.dataset.gpuiId);
                return new Promise((ok, fail) => { resolve = ok; reject = fail; });
            }
            const app = mountAccount(host, {mode, onSignIn:submit, onRecover:submit});
            const form = host.querySelector("form");
            const part = key => form.querySelector('[data-gpui-part="' + key + '"]');
            const email = part("email"), password = part("password"), reveal = part("reveal");
            const fields = password ? [email, password] : [email];
            const controls = [...form.querySelectorAll("input,button")];
            const full = {bounds:true, colors:true};
            function check(phase, {invalid = [], pressed = false, options} = {}) {
                for (const el of controls) {
                    const expected = {
                        id:el.dataset.gpuiId, action:el.dataset.gpuiAction, phase,
                        disabled:el.matches(":disabled"), focused:document.activeElement === el,
                        invalid:invalid.includes(el)
                    };
                    if (el === reveal) expected.pressed = pressed;
                    if (options?.bounds) {
                        const {x,y,width,height} = el.getBoundingClientRect();
                        expected.bounds = {x,y,width,height};
                    }
                    if (options?.colors) {
                        const {color,backgroundColor} = getComputedStyle(el);
                        expected.colors = {color,backgroundColor};
                    }
                    exact(app.inspect(expected.id, options), expected, el.dataset.gpuiPart);
                }
            }
            function edit(el, value) {
                el.value = value;
                el.dispatchEvent(new Event("input", {bubbles:true}));
            }
            try {
                email.setAttribute("aria-pressed", "true");
                check("idle", {options:full});
                const prior = app.inspect(email.dataset.gpuiId, full);
                const fresh = app.inspect(email.dataset.gpuiId, full);
                if (prior === fresh || prior.bounds === fresh.bounds || prior.colors === fresh.colors)
                    throw Error("Account inspection reused a snapshot");
                host.disabled = true;
                check("idle");
                host.disabled = false;
                let focused;
                email.addEventListener("focus", () => {
                    focused = fields.map(el => app.inspect(el.dataset.gpuiId));
                }, {once:true});
                form.requestSubmit();
                if (!focused?.every(s => s?.phase === "invalid" && s.invalid) || !focused[0].focused)
                    throw Error("Account validation unavailable on focus");
                check("invalid", {invalid:fields});
                edit(email, "invalid");
                check("invalid", {invalid:fields, options:{bounds:true}});
                edit(email, crypto.randomUUID() + "@example.invalid");
                if (password) {
                    check("invalid", {invalid:[password]});
                    edit(email, "");
                    form.requestSubmit();
                    check("invalid", {invalid:fields});
                    edit(password, crypto.randomUUID());
                    check("invalid", {invalid:[email]});
                    edit(email, crypto.randomUUID() + "@example.invalid");
                    reveal.click();
                }
                // A revealed password is still private. Block even discarded value reads.
                const rect = Element.prototype.getBoundingClientRect, style = window.getComputedStyle;
                try {
                    for (const el of fields) Object.defineProperty(el, "value", {
                        configurable:true, get() { throw Error("Account inspection read input content"); }
                    });
                    check("idle", {pressed:!!reveal, options:full});
                    Element.prototype.getBoundingClientRect = window.getComputedStyle = () => {
                        throw Error("Unexpected account inspection layout or style read");
                    };
                    check("idle", {pressed:!!reveal});
                } finally {
                    Element.prototype.getBoundingClientRect = rect;
                    window.getComputedStyle = style;
                    for (const el of fields) delete el.value;
                }
                part("submit").focus();
                form.requestSubmit();
                if (pending?.phase !== "pending" || !pending.disabled)
                    throw Error("Account pending state unavailable at callback entry");
                check("pending", {options:full});
                reject(Error(crypto.randomUUID()));
                await Promise.resolve();
                check("error", {options:{colors:true}});
                form.requestSubmit();
                check("pending");
                resolve();
                await Promise.resolve();
                check("success");
            } finally {
                app.destroy();
                host.remove();
            }
        }
    }""")
