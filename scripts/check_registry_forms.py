"""Compare registry error declarations with invalid submissions on live controls."""


def check_registry_forms(page, registry):
    components = registry["agents"]["components"]
    declared = {
        view: components[slug]["views"][view]["errors"]
        for slug, view in (
            ("account", "login"),
            ("account", "forgot-password"),
            ("combobox", "combobox"),
            ("otp-input", "otp-input"),
            ("settings", "settings"),
            ("tasks", "tasks"),
            ("invitations", "invitations"),
        )
    }
    page.evaluate("""async declared => {
        const {mountAccount} = await import("./account.js");
        const {mountCombobox} = await import("./combobox.js");
        const {mountOtpInput} = await import("./otp-input.js");
        const {mountSettings} = await import("./settings.js");
        const {mountInvitations} = await import("./invitations.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.className = "gk";
        const part = key => host.querySelector('[data-gpui-part="' + key + '"]');
        function edit(field, value) {
            field.value = value;
            field.dispatchEvent(new Event("input", {bubbles:true}));
        }

        // Match each record to the specific control, including repeated email parts.
        function exercise(view, instance, run) {
            const seen = new Map();
            function check(...expected) {
                const records = instance.errors();
                const tagged = host.querySelectorAll("[data-gpui-error]");
                if (tagged.length !== expected.length ||
                    expected.some(([el, code], i) => tagged[i] !== el || el.dataset.gpuiError !== code ||
                        !JSON.parse(el.dataset.gpuiState).invalid))
                    throw Error(view + " inconsistent inline error codes");
                if (!Array.isArray(records) || records.length !== expected.length)
                    throw Error(view + " error count mismatch");
                expected.forEach(([field, code], i) => {
                    const {gpuiId:id, gpuiPart:key} = field.dataset;
                    const record = records[i];
                    if (!id || !key || record.id !== id || record.code !== code ||
                        Object.keys(record).length !== 2 || field.ariaInvalid !== "true")
                        throw Error(view + " invalid error record at index " + i);
                    if (!seen.has(key)) seen.set(key, new Set());
                    seen.get(key).add(code);
                });
            }
            check();
            run(check);
            const errors = declared[view];
            if (Object.keys(errors).length !== seen.size)
                throw Error(view + " registry field count mismatch");
            for (const [key, codes] of seen) {
                const listed = errors[key];
                if (!Array.isArray(listed) || listed.length !== codes.size ||
                    ![...codes].every(code => listed.includes(code)))
                    throw Error(view + " registry code mismatch for " + key);
            }
        }

        try {
            const account = mountAccount(host, {mode:"login"});
            try {
                for (const view of ["login", "forgot-password"]) {
                    if (view === "forgot-password") account.setMode(view);
                    exercise(view, account, check => {
                        const email = part("email");
                        const password = view === "login" ? [[part("password"), "required"]] : [];
                        host.querySelector("form").requestSubmit();
                        check([email, "required"], ...password);
                        edit(email, "invalid");
                        check([email, "malformed"], ...password);
                    });
                }
            } finally { account.destroy(); }

            const form = host.appendChild(document.createElement("form"));
            form.addEventListener("submit", event => event.preventDefault());
            const picker = mountCombobox(form.appendChild(document.createElement("div")), {
                options:[{key:"one", label:"First"}], required:true
            });
            try {
                exercise("combobox", picker, check => {
                    form.requestSubmit();
                    check([part("input"), "required"]);
                    picker.reset();
                    check();
                });
            } finally {
                picker.destroy();
                form.remove();
            }

            const otp = mountOtpInput(host, {required:true});
            try {
                exercise("otp-input", otp, check => {
                    const input = part("input");
                    const inspect = () => otp.inspect(input.dataset.gpuiId);
                    function validate(code = "") {
                        const valid = code === "";
                        if (otp.validate() !== valid) throw Error("Unexpected code validation result");
                        if (code) check([input, code]);
                        else check();
                        if (inspect().invalid !== !valid) throw Error("Stale code inspection");
                    }
                    validate("required");
                    edit(input, "314");
                    validate("malformed");
                    edit(input, "314159");
                    validate();
                    if (JSON.stringify(inspect()).includes(input.value))
                        throw Error("Code disclosed by inspect");
                    otp.reset();
                    check();
                    if (input.value || inspect().invalid || JSON.parse(input.dataset.gpuiState).filled)
                        throw Error("Stale code after reset");
                    validate("required");
                });
            } finally { otp.destroy(); }
            if (host.childElementCount) throw Error("Code input left mounted after destroy");

            const {mountTasks} = await import("./tasks.js");
            const board = mountTasks(host);
            try {
                exercise("tasks", board, check => {
                    board.root.querySelector('[data-gpui-action="add"]').click();
                    const title = part("title");
                    board.root.querySelector('[data-gpui-action="save"]').click();
                    check([title, "required"]);
                    edit(title, "x".repeat(121));
                    check([title, "too-long"]);
                    edit(title, "x".repeat(120));
                    check();
                });
            } finally { board.destroy(); }

            const settings = mountSettings(host);
            try {
                exercise("settings", settings, check => {
                    const name = part("name");
                    edit(name, "");
                    settings.root.requestSubmit();
                    check([name, "required"]);
                    edit(name, "x".repeat(81));
                    check([name, "too-long"]);
                });
            } finally { settings.destroy(); }

            const invitations = mountInvitations(host);
            try {
                exercise("invitations", invitations, check => {
                    for (let i = 0; i < 3; ++i) part("add").click();
                    const [owner, blank, malformed, copy] =
                        host.querySelectorAll('[data-gpui-part="email"]');
                    edit(owner, "recipient@example.invalid");
                    edit(malformed, "invalid");
                    edit(copy, "RECIPIENT@example.invalid");
                    invitations.root.requestSubmit();
                    check([blank, "required"], [malformed, "malformed"], [copy, "duplicate"]);
                });
            } finally { invitations.destroy(); }
        } finally { host.remove(); }
    }""", declared)
