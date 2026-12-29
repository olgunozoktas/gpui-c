"""Check single-pass invitation retries and duplicate order after late changes."""


def check_invitation_prefix(page):
    page.evaluate("""async () => {
        const {mountInvitations} = await import("./invitations.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.className = "gk";
        const {root, inspect, destroy} = mountInvitations(host);
        const part = (key, parent = root) => parent.querySelector('[data-gpui-part="' + key + '"]');
        const list = part("list"), preview = part("preview");
        const address = i => i + "@example.invalid";
        const emails = [];
        function check(...duplicates) {
            const phase = duplicates.length ? "invalid" : "preview";
            if (JSON.parse(root.dataset.gpuiState).phase !== phase)
                throw Error("Wrong invitation phase after late change");
            emails.forEach((email, i) => {
                const error = part("error", list.children[i]), invalid = duplicates.includes(i);
                const current = inspect(email.dataset.gpuiId);
                if (current?.phase !== phase || current.invalid !== invalid ||
                    Boolean(JSON.parse(email.dataset.gpuiState).invalid) !== invalid ||
                    email.getAttribute("aria-invalid") !== (invalid ? "true" : null) ||
                    email.getAttribute("aria-describedby") !== (invalid ? error.id : null) ||
                    error.hidden === invalid ||
                    error.textContent !== (invalid ? "This address is already listed." : ""))
                    throw Error("Wrong invitation group state at row " + i);
            });
        }
        function retry(...duplicates) {
            preview.focus();
            const first = emails[duplicates[0]];
            let atFocus;
            first?.addEventListener("focus", () => {
                atFocus = inspect(first.dataset.gpuiId);
            }, {once:true});

            // Changing an error refreshes filled metadata. Count only untouched
            // valid fields, where the only value read should be validation.
            const prefix = emails.slice(0, 24), reads = prefix.map(() => 0);
            const value = Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, "value");
            prefix.forEach((email, i) => Object.defineProperty(email, "value", {
                ...value, get() { ++reads[i]; return value.get.call(this); }
            }));
            try {
                preview.click();
            } finally {
                for (const email of prefix) delete email.value;
            }
            if (reads.some(count => count !== 1))
                throw Error("Expected one validation read per unchanged invitation");
            if (first && (document.activeElement !== first || !atFocus?.focused ||
                          !atFocus.invalid || atFocus.phase !== "invalid"))
                throw Error("Wrong invitation focus after late change");
            check(...duplicates);
        }
        try {
            for (let i = 0; i < 28; ++i) {
                if (i) part("add").click();
                const email = part("email", list.lastElementChild);
                email.value = address(i);
                emails.push(email);
            }
            emails[27].value = address(25);
            retry(27);

            // Silently split the old pair and join two groups led by earlier rows.
            emails[24].value = address(2).toUpperCase();
            emails[25].value = address(1);
            emails[26].value = address(2);
            retry(24, 25, 26);

            // Promote a later row, then demote it and promote an earlier one.
            emails[2].value = address(1);
            emails[2].dispatchEvent(new Event("input", {bubbles:true}));
            check(2, 25, 26);
            emails[1].value = address(2);
            emails[1].dispatchEvent(new Event("change", {bubbles:true}));
            check(24, 25, 26);

            for (let i = 24; i < 27; ++i) emails[i].value = address(i);
            retry(27);
            emails[27].value = address(27);
            retry();
        } finally {
            destroy();
            host.remove();
        }
    }""")
