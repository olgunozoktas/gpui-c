"""Exercise invitation preview guards and same-turn recovery on a fresh form."""


def check_invitation_guards(page):
    page.evaluate("""async () => {
        const {mountInvitations} = await import("./invitations.js");
        const host = document.body.appendChild(document.createElement("fieldset"));
        host.className = "gk";
        const {root, destroy} = mountInvitations(host);
        const part = (key, parent = root) => parent.querySelector('[data-gpui-part="' + key + '"]');
        const phase = () => JSON.parse(root.dataset.gpuiState).phase;
        try {
            const list = part("list"), preview = part("preview");
            for (let i = 1; i < 32; ++i) part("add").click();
            [...list.children].forEach((row, i) => {
                part("email", row).value = i + "@example.invalid";
            });
            const row = list.lastElementChild;
            const email = part("email", row), role = part("role", row);
            const first = part("email"), error = part("error");

            let edit = 0;
            function guard(target, attribute) {
                const where = (target.dataset.gpuiPart || "host") + " " + attribute;
                first.value = "edit" + ++edit + "@example.invalid";
                first.dispatchEvent(new Event("input", {bubbles:true}));
                if (phase() !== "editing") throw Error("Expected editing before " + where);
                target.setAttribute(attribute, "true");
                // Force submit even when the native preview button cannot be clicked.
                root.requestSubmit();
                if (phase() !== "editing" || part("status").textContent)
                    throw Error("Preview ignored " + where);
                target.removeAttribute(attribute);
                root.requestSubmit();
                if (phase() !== "preview" || !error.hidden)
                    throw Error("Preview failed after restoring " + where);
            }
            for (const target of [host, root, part("footer"), preview, list, row,
                                  part("address", row), email, part("access", row), role]) {
                for (const attr of ["hidden", "inert", "aria-disabled", "aria-hidden"])
                    guard(target, attr);
            }
            for (const target of [email, role, preview, host]) guard(target, "disabled");

            const helper = row.appendChild(document.createElement("div"));
            helper.hidden = true;
            guard(email, "disabled");
            helper.remove();

            // A late blocker must prevent even the first row's validation and focus.
            first.value = "";
            first.dispatchEvent(new Event("input", {bubbles:true}));
            preview.focus();
            role.disabled = true;
            preview.click();
            if (phase() !== "editing" || !error.hidden || first.hasAttribute("aria-invalid") ||
                document.activeElement !== preview)
                throw Error("Blocked preview published feedback or moved focus");
            role.disabled = false;
            preview.click();
            if (phase() !== "invalid" || error.hidden || document.activeElement !== first)
                throw Error("Restored preview did not focus the first invalid address");
            let reads = 0;
            const get = Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, "value").get;
            Object.defineProperty(first, "value", {configurable:true, get() { ++reads; return get.call(this); }});
            role.disabled = true;
            root.requestSubmit();
            role.disabled = false;
            delete first.value;
            if (reads) throw Error("Blocked retry read addresses before checking all rows");
            first.value = "malformed";
            root.requestSubmit();
            if (error.textContent !== "Enter a valid email address.") throw Error("Stale blank message");
            first.value = "";
            root.requestSubmit();
            if (error.textContent !== "Enter an email address.") throw Error("Stale malformed message");
        } finally {
            destroy();
            host.remove();
        }
    }""")
