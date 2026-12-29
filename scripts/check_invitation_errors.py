"""Check published invitation errors without copying drafts into test reports."""


def check_invitation_errors(page):
    page.evaluate("""async () => {
        const {mountInvitations} = await import("./invitations.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.className = "gk";
        const shadow = host.attachShadow({mode:"open"});
        const {root, errors, destroy} = mountInvitations(shadow);
        const part = (key, parent = root) => parent.querySelector('[data-gpui-part="' + key + '"]');
        const list = part("list");
        const id = el => el.dataset.gpuiId;
        const address = "recipient@example.invalid";
        function edit(el, value, type = "input") {
            el.value = value;
            el.dispatchEvent(new Event(type, {bubbles:true}));
        }
        function exact(actual, expected) {
            if (!Array.isArray(actual) || actual.length !== expected.length ||
                Reflect.ownKeys(actual).length !== expected.length + 1)
                throw Error("Unexpected invitation error list");
            expected.forEach(([el, code], i) => {
                const item = actual[i];
                if (!item || Object.getPrototypeOf(item) !== Object.prototype ||
                    Reflect.ownKeys(item).length !== 2 || item.id !== id(el) || item.code !== code)
                    throw Error("Unexpected invitation error record at index " + i);
            });
        }
        function check(...expected) {
            const focused = shadow.activeElement;
            const first = errors(), second = errors();
            exact(first, expected);
            exact(second, expected);
            if (first === second || first.some((item, i) => item === second[i]))
                throw Error("Shared invitation error snapshot");
            if (shadow.activeElement !== focused) throw Error("Reading invitation errors moved focus");
            return first;
        }
        try {
            for (let i = 0; i < 4; ++i) part("add").click();
            const rows = [...list.children];
            const fields = rows.map(row => part("email", row));
            const [owner, blank, bad, copy, last] = fields;
            edit(owner, address);
            edit(bad, "malformed");
            edit(copy, address.toUpperCase());
            edit(last, address);
            check();

            const initial = [[blank,"required"], [bad,"malformed"], [copy,"duplicate"], [last,"duplicate"]];
            let atFocus;
            blank.addEventListener("focus", () => { atFocus = errors(); }, {once:true});
            root.requestSubmit();
            exact(atFocus, initial);
            if (shadow.activeElement !== blank) throw Error("Wrong first invitation error focus");
            const saved = check(...initial);

            // Silent assignments do not change published feedback. Even valid rows are private.
            bad.value = "";
            bad.dataset.extra = "unrelated";
            for (const el of fields) Object.defineProperty(el, "value", {
                configurable:true, get() { throw Error("Invitation errors read private input"); }
            });
            try { check(...initial); }
            finally { for (const el of fields) delete el.value; }
            root.requestSubmit();
            check([blank,"required"], [bad,"required"], [copy,"duplicate"], [last,"duplicate"]);
            edit(bad, "malformed", "change");
            check(...initial);

            rows[2].hidden = true;
            copy.setAttribute("form", "missing-owner");
            last.disabled = true;
            check([blank,"required"], [last,"duplicate"]);
            rows[2].hidden = last.disabled = false;
            copy.removeAttribute("form");
            const clone = blank.cloneNode(true);
            blank.replaceWith(clone);
            check(...initial.slice(1));
            clone.replaceWith(blank);
            host.inert = true;
            check();
            host.inert = false;
            const dialog = document.body.appendChild(document.createElement("dialog"));
            try {
                dialog.showModal();
                check();
            } finally { dialog.remove(); }
            check(...initial);

            // Changing the earliest occurrence promotes the next duplicate immediately.
            edit(owner, "another@example.invalid");
            check([blank,"required"], [bad,"malformed"], [last,"duplicate"]);
            edit(owner, address);
            check(...initial);
            part("remove", rows[0]).click();
            check([blank,"required"], [bad,"malformed"], [last,"duplicate"]);
            part("remove", rows[1]).click();
            list.prepend(rows[1]);
            check([bad,"malformed"], [last,"duplicate"]);
            rows[1].remove();
            edit(last, "last@example.invalid");
            check([bad,"malformed"]);
            edit(bad, "corrected@example.invalid");
            check();
            root.requestSubmit();
            check();
            exact(saved, initial);

            edit(copy, "");
            check();
            root.requestSubmit();
            check([copy,"required"]);
            root.reset();
            list.append(rows[3]);
            check();
            rows[3].remove();
            root.requestSubmit();
            check([part("email"),"required"]);
            destroy();
            shadow.append(root);
            check();
        } finally {
            destroy();
            host.remove();
        }
    }""")
