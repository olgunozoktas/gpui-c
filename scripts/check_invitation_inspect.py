"""Exercise synchronous inspection through invitation validation and row replacement."""


def check_invitation_inspect(page):
    page.evaluate("""async () => {
        const {mountInvitations} = await import("./invitations.js");
        const host = document.body.appendChild(document.createElement("fieldset"));
        host.className = "gk";
        const shadow = host.appendChild(document.createElement("div")).attachShadow({mode:"open"});
        const app = mountInvitations(shadow);
        const other = mountInvitations(host);
        const part = (key, parent = app.root) => parent.querySelector('[data-gpui-part="' + key + '"]');
        const id = el => el.dataset.gpuiId;
        const full = {bounds:true, colors:true};
        function missing(...ids) {
            for (const key of ids)
                if (app.inspect(key) !== null || app.inspect(key, full) !== null)
                    throw Error("Unavailable invitation control returned");
        }
        // Reject extra fields even on nested objects. Never log draft or snapshot contents.
        function exact(actual, expected) {
            if (!actual || Object.getPrototypeOf(actual) !== Object.prototype ||
                Reflect.ownKeys(actual).length !== Object.keys(expected).length)
                throw Error("Unexpected invitation inspection fields");
            for (const [key, value] of Object.entries(expected)) {
                if (typeof value === "object") exact(actual[key], value);
                else if (actual[key] !== value) throw Error("Wrong invitation state for " + key);
            }
        }
        function check(el, phase = "editing", options) {
            const expected = {
                id:id(el), action:el.dataset.gpuiAction, phase,
                invalid:el.getAttribute("aria-invalid") === "true",
                disabled:el.matches(":disabled"), focused:shadow.activeElement === el
            };
            if (el.matches("select")) expected.index = el.selectedIndex;
            if (options?.bounds) {
                const {x,y,width,height} = el.getBoundingClientRect();
                expected.bounds = {x,y,width,height};
            }
            if (options?.colors) {
                const {color,backgroundColor} = getComputedStyle(el);
                expected.colors = {color,backgroundColor};
            }
            const snapshot = app.inspect(id(el), options);
            exact(snapshot, expected);
            return snapshot;
        }
        try {
            const add = part("add"), preview = part("preview"), reset = part("reset");
            const list = part("list"), row = part("row"), email = part("email");
            const role = part("role"), remove = part("remove");
            missing(null, undefined, 0, {}, [id(email)], id(app.root), id(row), id(email) + "]",
                    id(part("email", other.root)), id(part("reset", other.root)));
            check(remove);
            check(add, "editing", {bounds:true});
            email.value = "draft@example.invalid";
            email.dataset.extra = "unrelated";
            add.click();
            const second = list.lastElementChild, duplicate = part("email", second);
            duplicate.value = email.value.toUpperCase();
            const before = check(duplicate, "editing", full);
            check(remove);
            preview.click();
            const invalid = check(duplicate, "invalid", full);
            if (!invalid.invalid || !invalid.focused || before.invalid || before.phase !== "editing")
                throw Error("Duplicate validation or snapshot isolation failed");
            for (const el of [email, role, remove, add, preview, reset]) check(el, "invalid");
            role.selectedIndex = 1;
            role.dispatchEvent(new Event("change", {bubbles:true}));
            check(role, "invalid", {colors:true});
            duplicate.value = "new@example.invalid";
            duplicate.dispatchEvent(new Event("input", {bubbles:true}));
            check(duplicate);
            preview.click();
            check(preview, "preview");
            check(email, "preview", full);

            const clone = email.cloneNode(true);
            email.replaceWith(clone);
            missing(id(email));
            clone.replaceWith(email);
            const address = email.parentNode;
            second.append(email);
            missing(id(email));
            address.append(email);
            check(email, "preview");
            remove.click();
            list.prepend(row);
            missing(id(email), id(role), id(remove));
            row.remove();
            check(duplicate);
            check(part("remove"));
            reset.click();
            list.append(second);
            missing(id(duplicate), id(part("role", second)), id(part("remove", second)));
            second.remove();
            const current = part("email");
            if (!check(current).focused) throw Error("Reset focus lost");
            host.disabled = true;
            check(current);
            host.disabled = false;
            host.inert = true;
            missing(id(current), id(add));
            host.inert = false;
            const dialog = document.body.appendChild(document.createElement("dialog"));
            try {
                dialog.showModal();
                missing(id(current), id(preview));
            } finally { dialog.remove(); }
            app.destroy();
            shadow.append(app.root);
            missing(id(current), id(reset));
        } finally {
            app.destroy();
            other.destroy();
            host.remove();
        }
    }""")
