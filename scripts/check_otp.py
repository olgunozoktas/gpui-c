"""Check the standalone masked input without logging the editable value."""


def check_otp(page):
    fixture = page.evaluate_handle("""async () => {
        const {mountOtpInput} = await import("./otp-input.js");
        const form = document.body.appendChild(document.createElement("form"));
        form.className = "gk";
        const mount = required => mountOtpInput(form.appendChild(document.createElement("div")), {required});
        const a = mount(true), b = mount(false);
        const field = app => app.root.querySelector('input[data-gpui-part="input"]');
        const input = field(a), other = field(b);
        const id = input.dataset.gpuiId;
        function check(ok, message) {
            if (!ok) throw Error("OTP: " + message);
        }
        function verify(code) {
            const errors = a.errors(), info = a.inspect(id);
            const state = JSON.parse(input.dataset.gpuiState);
            check(info?.id === id && info.action === "set" && info.focused === (document.activeElement === input),
                "invalid control identity or focus");
            check(errors.length === (code ? 1 : 0) && (!code || (errors[0].id === id &&
                errors[0].code === code && Reflect.ownKeys(errors[0]).length === 2)), "wrong error snapshot");
            check(info.invalid === !!code && !!state.invalid === !!code &&
                input.matches('[aria-invalid="true"]') === !!code &&
                input.dataset.gpuiError === code, "inconsistent validation metadata");
            const rootState = JSON.parse(a.root.dataset.gpuiState);
            check(state.filled === !!input.value && info.complete === /^[0-9]{6}$/.test(input.value) &&
                rootState.complete === info.complete && rootState.invalid === info.invalid,
                "stale presence or completion state");
            if (code) {
                const refs = (input.getAttribute("aria-describedby") || "").split(" ");
                check(refs.some(ref => {
                    const el = document.getElementById(ref);
                    return el && a.root.contains(el) && !el.hidden && el.textContent.trim() &&
                        el.matches('[role="alert"],[role="status"],[aria-live]');
                }), "missing linked validation feedback");
            }
        }
        return {form, a, b, input, other, id, check, verify};
    }""")
    try:
        fixture.evaluate("""({a,b,input,other,id,check,verify}) => {
            check(id && other.dataset.gpuiId !== id && input.id !== other.id &&
                a.inspect(other.dataset.gpuiId) === null && b.inspect(id) === null,
                "cross-mount identity collision");
            check(input.type === "password" && input.inputMode === "numeric" && input.maxLength === 6 &&
                input.required && input.labels[0]?.textContent.trim(), "missing masked input semantics");
            verify();
            check(b.validate() && !b.errors().length, "optional empty field rejected");
            const full = a.inspect(id, {bounds:true, colors:true});
            const rect = input.getBoundingClientRect(), style = getComputedStyle(input);
            check(["x","y","width","height"].every(k => full.bounds[k] === rect[k]) &&
                full.colors.color === style.color && full.colors.backgroundColor === style.backgroundColor,
                "incorrect control geometry or colors");
            const clone = input.cloneNode(true);
            input.replaceWith(clone);
            check(a.inspect(id) === null, "accepted replacement input");
            clone.replaceWith(input);
            let atFocus;
            input.addEventListener("focus", () => {
                atFocus = a.inspect(id)?.invalid && a.errors()[0]?.code === "required" &&
                    input.dataset.gpuiError === "required" && JSON.parse(input.dataset.gpuiState).invalid;
            }, {once:true});
            check(a.validate() === false && atFocus && document.activeElement === input,
                "validation feedback missing on first focus");
            verify("required");
        }""")
        page.keyboard.insert_text("７-３")
        fixture.evaluate("""({input,check,verify}) => {
            check(input.value === "73", "formatted partial edit failed");
            verify("malformed");
        }""")
        page.keyboard.insert_text("٨ ۴ 19")
        fixture.evaluate("""async ({a,b,input,other,id,form,check,verify}) => {
            const secret = input.value;
            check(secret === "738419" && a.validate() === true, "valid correction rejected");
            verify();
            check(!JSON.stringify([a.inspect(id), a.errors()]).includes(secret) &&
                !a.root.textContent.includes(secret) &&
                ![a.root,...a.root.querySelectorAll("*")].some(el =>
                    Array.from(el.attributes).some(attr => attr.value.includes(secret))),
                "code reached public state");
            check(!other.value && !b.errors().length, "second mount changed");
            const tick = () => new Promise(resolve => setTimeout(resolve, 0));
            form.addEventListener("reset", event => event.preventDefault(), {once:true});
            form.reset();
            await tick();
            check(input.value === secret, "canceled reset changed draft");
            input.value = secret.slice(0, 3);
            input.dispatchEvent(new Event("input", {bubbles:true}));
            input.blur();
            verify("malformed");
            for (const attr of ["hidden", "inert"]) {
                a.root[attr] = true;
                check(a.inspect(id) === null && !a.errors().length, "unavailable input exposed");
                a.root[attr] = false;
            }
            input.disabled = true;
            check(a.inspect(id)?.disabled, "disabled input reported enabled");
            input.disabled = false;
            form.reset();
            await tick();
            check(!input.value, "native reset retained draft");
            verify();
            a.validate();
            form.reset();
            a.validate();
            await tick();
            verify("required");
            a.reset();
            verify();
            const reset = a.root.querySelector('button[data-gpui-part="reset"]');
            check(a.inspect(reset.dataset.gpuiId)?.action === "reset", "reset action not discoverable");
            input.value = secret;
            input.dispatchEvent(new Event("input", {bubbles:true}));
            input.readOnly = true;
            check(a.inspect(reset.dataset.gpuiId).disabled, "clear still reports enabled");
            await tick();
            check(reset.disabled, "read-only clear in tab order");
            reset.click();
            check(input.value === secret && a.inspect(id).readOnly, "reset edited read-only input");
            input.readOnly = false;
            await tick();
            reset.click();
            check(!input.value && document.activeElement === input, "reset did not clear and focus");
            verify();
            input.value = secret;
            input.dispatchEvent(new Event("input", {bubbles:true}));
            a.destroy();
            check(!input.value && !a.root.isConnected && a.inspect(id) === null && !a.errors().length,
                "stale draft or control after teardown");
            other.focus();
            a.reset();
            a.validate();
            check(document.activeElement === other && b.inspect(other.dataset.gpuiId)?.focused,
                "stale API stole focus from another mount");
        }""")
    finally:
        fixture.evaluate("({form,a,b}) => { a.destroy(); b.destroy(); form.remove(); }")
        fixture.dispose()
