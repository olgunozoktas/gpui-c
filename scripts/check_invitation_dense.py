"""Exercise dense invitation groups across retries and native owner changes."""


def check_invitation_dense(page):
    page.evaluate("""async () => {
        const {mountInvitations} = await import("./invitations.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.className = "gk";
        const {root, inspect, destroy} = mountInvitations(host);
        const other = host.appendChild(document.createElement("form"));
        other.id = root.dataset.gpuiId + "-other";
        const part = (key, parent = root) => parent.querySelector('[data-gpui-part="' + key + '"]');
        const list = part("list"), preview = part("preview");
        const state = el => JSON.parse(el.dataset.gpuiState);
        const snapshot = el => inspect(el.dataset.gpuiId);
        const address = i => i + "@example.invalid";
        const emails = [];

        function check(phase, ...leaders) {
            if (state(root).phase !== phase || state(root).count !== emails.length)
                throw Error("Wrong dense invitation phase or count");
            emails.forEach((email, i) => {
                const error = part("error", list.children[i]), current = snapshot(email);
                const invalid = phase === "invalid" && !leaders.includes(i);
                if (current?.phase !== phase || current.invalid !== invalid ||
                    Boolean(state(email).invalid) !== invalid ||
                    email.getAttribute("aria-invalid") !== (invalid ? "true" : null) ||
                    email.getAttribute("aria-describedby") !== (invalid ? error.id : null) ||
                    error.hidden === invalid ||
                    error.textContent !== (invalid ? "This address is already listed." : ""))
                    throw Error("Inconsistent dense invitation at row " + i);
            });
        }
        function retry(...leaders) {
            const first = emails.find((_, i) => !leaders.includes(i));
            preview.focus();
            let atFocus;
            first.addEventListener("focus", () => { atFocus = snapshot(first); }, {once:true});
            preview.click();
            if (document.activeElement !== first || !atFocus?.focused ||
                !atFocus.invalid || atFocus.phase !== "invalid")
                throw Error("Wrong dense invitation focus or state");
            check("invalid", ...leaders);
        }
        try {
            for (let i = 0; i < 128; ++i) {
                if (i) part("add").click();
                const email = part("email", list.lastElementChild);
                email.value = i % 2 ? address(0).toUpperCase() : address(0);
                emails.push(email);
            }
            retry(0);
            retry(0);
            emails[0].value = address(1);
            emails[0].dispatchEvent(new Event("input", {bubbles:true}));
            check("invalid", 0, 1);

            // Split silently, then move the first row between the two groups.
            emails.forEach((email, i) => email.value = address(i % 2));
            retry(0, 1);
            emails[0].value = address(1);
            retry(0, 2);
            emails[0].value = address(2);
            emails[0].dispatchEvent(new Event("change", {bubbles:true}));
            check("invalid", 0, 1, 2);

            // A blocked preview must leave existing feedback intact.
            emails.forEach((email, i) => email.value = address(i));
            for (const control of [emails.at(-1), part("role", list.lastElementChild), preview]) {
                control.setAttribute("form", other.id);
                if (control.form !== other || snapshot(control) !== null)
                    throw Error("Redirected invitation control still available");
                root.requestSubmit();
                control.removeAttribute("form");
                check("invalid", 0, 1, 2);
            }
            preview.click();
            check("preview");
        } finally {
            destroy();
            host.remove();
        }
    }""")
