"""Compare synchronous invitation edits with a fresh scan in document order."""


def check_invitation_edits(page):
    page.evaluate("""async () => {
        const {mountInvitations} = await import("./invitations.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.className = "gk";
        const {root, inspect, destroy} = mountInvitations(host);
        const part = (key, parent = root) => parent.querySelector('[data-gpui-part="' + key + '"]');
        const state = el => JSON.parse(el.dataset.gpuiState);
        const address = i => "person" + i + "@example.invalid";
        const fields = [];
        let step = 0;

        function check(submitted = false) {
            ++step;
            const keys = fields.map(({email}) => email.value.trim().toLowerCase());
            const messages = fields.map(({email}, i) => {
                if (!keys[i]) return "Enter an email address.";
                if (email.validity.typeMismatch) return "Enter a valid email address.";
                return keys.indexOf(keys[i]) === i ? "" : "This address is already listed.";
            });
            const first = messages.findIndex(Boolean);
            const phase = first >= 0 ? "invalid" : submitted ? "preview" : "editing";
            if (state(root).phase !== phase || state(root).count !== fields.length)
                throw Error("Invitation phase or count mismatch at step " + step);
            if (submitted && first >= 0 && document.activeElement !== fields[first].email)
                throw Error("Wrong first invalid invitation at step " + step);
            fields.forEach(({email, error, id}, i) => {
                const invalid = !!messages[i], snapshot = inspect(id), published = state(email);
                if (error.hidden !== !invalid || error.textContent !== messages[i] ||
                    email.getAttribute("aria-invalid") !== (invalid ? "true" : null) ||
                    email.getAttribute("aria-describedby") !== (invalid ? error.id : null) ||
                    !!published.invalid !== invalid || published.filled !== !!email.value ||
                    snapshot?.invalid !== invalid || snapshot.phase !== phase)
                    throw Error("Invitation mismatch at step " + step + ", row " + i);
            });
        }
        function edit(i, value, type) {
            const {email} = fields[i];
            email.value = value;
            email.dispatchEvent(new Event(type, {bubbles:true}));
        }
        try {
            // Leave the last field empty so every intermediate edit must validate.
            for (let i = 0; i < 40; ++i) {
                if (i) part("add").click();
                const row = part("list").lastElementChild, email = part("email", row);
                fields.push({email, error:part("error", row), id:email.dataset.gpuiId});
                if (i < 39) edit(i, address(i % 9), "input");
            }
            root.requestSubmit();
            check(true);
            // An unrelated row must stay untouched during a single-field edit.
            const untouched = fields[38].email;
            Object.defineProperty(untouched, "value", {
                configurable:true, get() { throw Error("Unrelated invitation read during edit"); }
            });
            try { edit(0, address(2), "input"); }
            finally { delete untouched.value; }
            check();
            // Move owners between overlapping groups, including repeated malformed values.
            for (let n = 0; n < 195; ++n) {
                const i = n * 17 % 39, key = address(n % 7);
                const value = [key, "", key.toUpperCase(), "bad@@example.invalid", address(i),
                               "name@localhost", "bad@@example.invalid", key][n % 8];
                edit(i, value, n % 3 ? "input" : "change");
                check();
            }
            for (let i = 0; i < fields.length; ++i) {
                edit(i, address(i), "change");
                check();
            }
            // Preview must pick up silent assignments even during an invalid retry.
            fields[30].email.value = address(5).toUpperCase();
            root.requestSubmit();
            check(true);
            fields[5].email.value = address(30);
            root.requestSubmit();
            check(true);
        } finally {
            destroy();
            host.remove();
        }
    }""")
