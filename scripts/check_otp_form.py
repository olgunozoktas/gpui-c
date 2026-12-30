"""Check native keyboard submission and reset with two unnamed masked fields."""


def check_otp_form(page):
    fixture = page.evaluate_handle("""async () => {
        const {mountOtpInput} = await import("./otp-input.js");
        const form = document.body.appendChild(document.createElement("form"));
        form.className = "gk";
        const apps = ["First verification code", "Second verification code"].map(label =>
            mountOtpInput(form.appendChild(document.createElement("div")), {label, required:true}));
        const inputs = apps.map(app => app.root.querySelector("input"));
        const submit = form.appendChild(document.createElement("button"));
        submit.type = "submit";
        submit.textContent = "Check both codes";
        const reset = form.appendChild(document.createElement("button"));
        reset.type = "reset";
        reset.textContent = "Reset both fields";
        let submissions = 0, leaked = false;
        form.addEventListener("submit", event => {
            event.preventDefault();
            submissions++;
            leaked ||= !new FormData(form).entries().next().done;
        });
        function verify(focus, count, codes) {
            if (submissions !== count) throw Error("Unexpected number of form submissions");
            if (leaked || !new FormData(form).entries().next().done)
                throw Error("Masked code unexpectedly included in FormData");
            if (focus !== null && document.activeElement !== inputs[focus])
                throw Error("Focus did not reach the first invalid field");
            apps.forEach((app, index) => {
                const input = inputs[index], id = input.dataset.gpuiId;
                const code = codes[index] ?? undefined;
                const errors = app.errors(), state = app.inspect(id);
                const meta = JSON.parse(input.dataset.gpuiState);
                if (!state || state.focused !== (document.activeElement === input) ||
                    state.invalid !== !!code || state.complete !== (input.value.length === 6) ||
                    meta.filled !== !!input.value || !!meta.invalid !== !!code ||
                    input.matches('[aria-invalid=true]') !== !!code || input.dataset.gpuiError !== code ||
                    errors.length !== Number(!!code) ||
                    (code && (errors[0].id !== id || errors[0].code !== code)))
                    throw Error("Inconsistent form feedback at field " + index);
            });
        }
        inputs[1].focus();
        return {apps, form, inputs, reset, verify};
    }""")

    def verify(focus, submissions, first=None, second=None):
        fixture.evaluate("({verify}, args) => verify(...args)", [focus, submissions, [first, second]])

    try:
        page.keyboard.insert_text("43")
        page.keyboard.press("Enter")
        verify(0, 0, "required", "malformed")
        page.keyboard.insert_text("123 456")
        verify(0, 0, None, "malformed")
        page.keyboard.press("Enter")
        verify(1, 0, None, "malformed")
        page.keyboard.press("End")
        page.keyboard.insert_text("2187")
        verify(1, 0)
        page.keyboard.press("Enter")
        verify(1, 1)

        # Reset a mix of invalid and complete values with the host's native button.
        page.keyboard.press("Backspace")
        page.keyboard.press("Enter")
        verify(1, 1, None, "malformed")
        fixture.evaluate("({reset}) => reset.focus()")
        page.keyboard.press("Enter")
        fixture.evaluate("""async ({inputs}) => {
            await new Promise(resolve => setTimeout(resolve, 0));
            if (inputs.some(input => input.value)) throw Error("A masked field survived native reset");
        }""")
        verify(None, 1)
        fixture.evaluate("({inputs}) => inputs[1].focus()")
        page.keyboard.press("Enter")
        verify(0, 1, "required", "required")
    finally:
        fixture.evaluate("({form, apps}) => { apps.forEach(app => app.destroy()); form.remove(); }")
        fixture.dispose()

    page.evaluate("""async () => {
        const {mountOtpInput} = await import("./otp-input.js");
        const form = document.body.appendChild(document.createElement("form"));
        const group = form.appendChild(document.createElement("fieldset"));
        const app = mountOtpInput(group, {required:true});
        const input = group.querySelector("input"), clear = group.querySelector("button");
        const id = input.dataset.gpuiId;
        const tick = () => new Promise(resolve => setTimeout(resolve, 0));
        const state = node => JSON.parse(node.dataset.gpuiState);
        function quiet() {
            if (app.errors().length || app.inspect(id).invalid || state(app.root).invalid ||
                state(input).invalid || input.hasAttribute("aria-invalid") || input.dataset.gpuiError)
                throw Error("Stale validation feedback");
        }
        try {
            input.value = "12";
            app.validate();
            form.addEventListener("reset", () => app.validate(), {once:true});
            form.reset();
            await tick();
            quiet();
            if (state(input).filled || state(app.root).complete) throw Error("Stale reset state");
            for (const [node, prop] of [[input,"disabled"], [input,"readOnly"], [group,"disabled"]]) {
                app.validate();
                node[prop] = true;
                input.blur();
                await tick();
                quiet();
                if (!app.inspect(clear.dataset.gpuiId).disabled) throw Error("Clear still active");
                node[prop] = false;
                await tick();
            }
            input.setAttribute("form", "not-owned");
            input.value = "123456";
            input.dispatchEvent(new Event("input", {bubbles:true}));
            if (app.inspect(id) || state(app.root).complete) throw Error("Moved field updated root");
            input.removeAttribute("form");
            let events = 0;
            input.addEventListener("input", () => events++);
            input.addEventListener("focus", () => app.destroy(), {once:true});
            clear.click();
            if (events || app.root.isConnected) throw Error("Stale clear after unmount");
        } finally {
            app.destroy();
            form.remove();
        }
    }""")
