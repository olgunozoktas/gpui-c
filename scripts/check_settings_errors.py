"""Check settings error snapshots without exposing workspace drafts."""


def check_settings_errors(page):
    page.evaluate("""async () => {
        const {mountSettings} = await import("./settings.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.className = "gk";
        const shadow = host.attachShadow({mode:"open"});
        let settle;
        const {root, errors, destroy} = mountSettings(shadow, {
            onSave:() => new Promise(resolve => settle = resolve)
        });
        const part = key => root.querySelector('[data-gpui-part="' + key + '"]');
        const name = part("name"), id = name.dataset.gpuiId;
        const fields = [name, part("appearance"), part("notifications")];
        function edit(value, type = "input") {
            name.value = value;
            name.dispatchEvent(new Event(type, {bubbles:true}));
        }
        function exact(actual, code) {
            const count = code ? 1 : 0;
            if (!Array.isArray(actual) || actual.length !== count ||
                Reflect.ownKeys(actual).length !== count + 1)
                throw Error("Unexpected settings error list");
            const item = actual[0];
            if (code && (!item || Object.getPrototypeOf(item) !== Object.prototype ||
                Reflect.ownKeys(item).length !== 2 || item.id !== id || item.code !== code))
                throw Error("Unexpected settings error record");
        }
        function check(code) {
            const focused = shadow.activeElement;
            for (const el of fields) Object.defineProperty(el, "value", {
                configurable:true, get() { throw Error("Settings errors read private input"); }
            });
            try {
                const first = errors(), second = errors();
                exact(first, code);
                exact(second, code);
                if (first === second || (code && first[0] === second[0]))
                    throw Error("Shared settings error snapshot");
                if (shadow.activeElement !== focused) throw Error("Reading settings errors moved focus");
                return first;
            } finally { for (const el of fields) delete el.value; }
        }
        try {
            check();
            edit(" ");
            check();
            let atFocus;
            name.addEventListener("focus", () => { atFocus = errors(); }, {once:true});
            root.requestSubmit();
            exact(atFocus, "required");
            const saved = check("required");

            // Only published feedback changes the code, even across silent assignments.
            name.value = "x".repeat(81);
            check("required");
            root.requestSubmit();
            check("too-long");
            edit("", "change");
            check("required");
            edit("x".repeat(81));
            check("too-long");
            name.value = "x".repeat(80);
            check("too-long");

            name.disabled = true;
            check("too-long");
            name.disabled = false;
            name.setAttribute("aria-invalid", "false");
            check();
            name.setAttribute("aria-invalid", "true");
            check("too-long");
            name.setAttribute("form", "missing-owner");
            check();
            name.removeAttribute("form");
            const clone = name.cloneNode(true);
            name.replaceWith(clone);
            check();
            clone.replaceWith(name);
            name.parentNode.hidden = true;
            check();
            name.parentNode.hidden = false;
            host.inert = true;
            check();
            host.inert = false;
            const dialog = document.body.appendChild(document.createElement("dialog"));
            try {
                dialog.showModal();
                check();
            } finally { dialog.remove(); }
            check("too-long");

            root.reset();
            check();
            edit("");
            root.requestSubmit();
            check("required");
            edit("x".repeat(80));
            check();
            root.requestSubmit();
            check();
            settle(false);
            await Promise.resolve();
            if (part("status").dataset.phase !== "rejected") throw Error("Expected settings rejection");
            check();
            exact(saved, "required");

            edit("");
            root.requestSubmit();
            check("required");
            destroy();
            shadow.append(root);
            check();
        } finally {
            destroy();
            host.remove();
        }
    }""")
