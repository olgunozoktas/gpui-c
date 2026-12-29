"""Recheck live invitation addresses on preview, including edits without events."""


def check_invitation_recheck(page):
    page.evaluate("""async () => {
        const {mountInvitations} = await import("./invitations.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.className = "gk";
        const {root, inspect, destroy} = mountInvitations(host);
        const part = (key, parent = root) => parent.querySelector('[data-gpui-part="' + key + '"]');
        const list = part("list"), preview = part("preview");
        const state = el => JSON.parse(el.dataset.gpuiState);
        const snapshot = el => inspect(el.dataset.gpuiId);
        function check(phase, ...errors) {
            if (state(root).phase !== phase || state(root).count !== list.childElementCount)
                throw Error("Wrong invitation phase or count after recheck");
            [...list.children].forEach((row, i) => {
                const email = part("email", row), error = part("error", row);
                const invalid = errors.includes(email), current = snapshot(email);
                if (current?.phase !== phase || current.invalid !== invalid ||
                    Boolean(state(email).invalid) !== invalid ||
                    email.getAttribute("aria-invalid") !== (invalid ? "true" : null) ||
                    email.getAttribute("aria-describedby") !== (invalid ? error.id : null) ||
                    error.hidden === invalid || Boolean(error.textContent) !== invalid)
                    throw Error("Inconsistent invitation error at row " + i);
            });
        }
        function submit(...errors) {
            const first = errors[0];
            preview.focus();
            let atFocus;
            if (first) first.addEventListener("focus", () => {
                atFocus = snapshot(first);
            }, {once:true});
            preview.click();
            check(first ? "invalid" : "preview", ...errors);
            if (first && (document.activeElement !== first || !atFocus?.focused ||
                          !atFocus.invalid || atFocus.phase !== "invalid"))
                throw Error("First invitation error unavailable on focus");
        }
        try {
            for (const size of [32, 24]) {
                for (let i = 1; i < size; ++i) part("add").click();
                const rows = [...list.children];
                const emails = rows.map(row => part("email", row));
                const address = i => i + "@example.invalid";
                emails.forEach((email, i) => email.value = address(i));
                submit();

                // Only preview observes these changes, even while already invalid.
                const first = emails[3], second = emails[11], third = emails[17];
                const last = emails.at(-1);
                second.value = first.value.toUpperCase();
                third.value = first.value;
                emails[1].value = "";
                last.value = "malformed";
                submit(emails[1], second, third, last);
                emails[1].value = address(1);
                last.value = address(size - 1);
                submit(second, third);

                first.value = address(33);
                first.dispatchEvent(new Event("input", {bubbles:true}));
                check("invalid", third);
                submit(third);
                part("remove", rows[11]).click();
                check("editing");
                if (snapshot(second) !== null || document.activeElement !== emails[12])
                    throw Error("Wrong invitation retirement or focus after promotion");
                submit();

                last.value = third.value.toUpperCase();
                submit(last);
                last.value = address(size - 1);
                submit();
                third.value = "";
                submit(third);
                part("reset").click();
                check("editing");
                if (list.childElementCount !== 1 || document.activeElement !== part("email") ||
                    emails.some(email => email.value || snapshot(email) !== null))
                    throw Error("Invitation reset retained previous recipients or lost focus");
            }
        } finally {
            destroy();
            host.remove();
        }
    }""")
