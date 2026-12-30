"""Check published account field errors without reporting editable or callback data."""


def check_account_errors(page):
    page.evaluate("""async () => {
        const {mountAccount} = await import("./account.js");
        function exact(actual, expected) {
            if (!Array.isArray(actual) || actual.length !== expected.length ||
                Reflect.ownKeys(actual).length !== expected.length + 1)
                throw Error("Unexpected account error list");
            expected.forEach(([id, code], i) => {
                const item = actual[i];
                if (!item || Object.getPrototypeOf(item) !== Object.prototype ||
                    Reflect.ownKeys(item).length !== 2)
                    throw Error("Unexpected account error fields at index " + i);
                for (const [key, value] of Object.entries({id, code})) {
                    const field = Object.getOwnPropertyDescriptor(item, key);
                    if (!field?.enumerable || field.value !== value)
                        throw Error("Wrong account error " + key + " at index " + i);
                }
            });
        }
        function edit(el, value) {
            el.value = value;
            el.dispatchEvent(new Event("input", {bubbles:true}));
        }
        for (const mode of ["login", "forgot-password"]) {
            const host = document.body.appendChild(document.createElement("div"));
            host.className = "gk";
            let resolve, reject, atSubmit;
            function submit() {
                atSubmit = errors();
                return new Promise((ok, fail) => { resolve = ok; reject = fail; });
            }
            const {errors, inspect, setMode, destroy} = mountAccount(host, {
                mode, onSignIn:submit, onRecover:submit
            });
            const form = host.querySelector("form");
            const part = key => form.querySelector('[data-gpui-part="' + key + '"]');
            const email = part("email"), password = part("password");
            const fields = password ? [email, password] : [email];
            const required = fields.map(el => [el.dataset.gpuiId, "required"]);
            const malformed = [email.dataset.gpuiId, "malformed"];
            const remaining = required.slice(1);
            const address = crypto.randomUUID() + "@example.invalid";
            function check(...expected) {
                const focused = document.activeElement;
                const first = errors(), second = errors();
                exact(first, expected);
                exact(second, expected);
                if (first === second || first.some((item, i) => item === second[i]))
                    throw Error("Shared account error snapshot");
                if (document.activeElement !== focused) throw Error("Account errors moved focus");
                return first;
            }
            try {
                check();
                let atFocus;
                email.addEventListener("focus", () => { atFocus = errors(); }, {once:true});
                form.requestSubmit();
                exact(atFocus, required);
                if (document.activeElement !== email) throw Error("Wrong first account error focus");
                const saved = check(...required);
                edit(email, "invalid");
                check(malformed, ...remaining);

                // A silent correction changes native validity but leaves published errors intact.
                email.value = address;
                if (password) part("reveal").click();
                for (const el of fields) Object.defineProperty(el, "value", {
                    configurable:true, get() { throw Error("Account errors read private input"); }
                });
                try { check(malformed, ...remaining); }
                finally { for (const el of fields) delete el.value; }

                email.disabled = true;
                check(malformed, ...remaining);
                email.disabled = false;
                email.setAttribute("form", "missing-owner");
                check(...remaining);
                email.removeAttribute("form");
                const clone = email.cloneNode(true);
                email.replaceWith(clone);
                check(...remaining);
                clone.replaceWith(email);
                host.inert = true;
                check();
                host.inert = false;
                check(malformed, ...remaining);

                edit(email, address);
                check(...remaining);
                if (password) {
                    edit(email, "invalid");
                    check(malformed, ...remaining);
                    edit(password, crypto.randomUUID());
                    check(malformed);
                    edit(password, "");
                    check(malformed, ...remaining);
                    edit(email, address);
                    check(...remaining);
                    form.requestSubmit();
                    if (document.activeElement !== password) throw Error("Missing password focus");
                    edit(email, "");
                    form.requestSubmit();
                    check(...required);
                    edit(password, crypto.randomUUID());
                    check(required[0]);
                    edit(email, address);
                }
                check();
                form.requestSubmit();
                exact(atSubmit, []);
                check();
                reject(Error(crypto.randomUUID()));
                await Promise.resolve();
                if (inspect(email.dataset.gpuiId)?.phase !== "error")
                    throw Error("Missing account rejection");
                check();
                form.requestSubmit();
                check();
                resolve();
                await Promise.resolve();
                if (inspect(email.dataset.gpuiId)?.phase !== "success")
                    throw Error("Missing account retry completion");
                check();
                exact(saved, required);

                form.requestSubmit();
                check(...required);
                form.reset();
                await new Promise(done => setTimeout(done, 0));
                check();
                form.requestSubmit();
                check(...required);
                setMode(password ? "forgot-password" : "login");
                check();
                setMode(mode);
                check();
                host.querySelector("form").requestSubmit();
                check(...required);
                destroy();
                host.append(form);
                check();
            } finally {
                destroy();
                host.remove();
            }
        }
    }""")
