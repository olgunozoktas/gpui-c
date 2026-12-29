"""Check local inbox inspection against live controls and their rendered styles."""


def check_inbox_inspect(page):
    page.evaluate("""async () => {
        const {mountInbox} = await import("./inbox.js");
        const host = document.body.appendChild(document.createElement("fieldset"));
        host.className = "gk";
        host.dataset.mode = "dark";
        const items = Array.from("abc", key => ({
            key, title:"PrivateTitle " + key, detail:"PrivateDetail",
            time:"PrivateTime", read:key === "b"
        }));
        const mount = () => mountInbox(host, {id:"team", items, pageSize:2});
        let app = mount();
        const action = name => app.root.querySelector('[data-gpui-action="' + name + '"]');
        const full = {bounds:true, colors:true};
        const rowId = "team:toggle:a";
        function missing(id) {
            if (app.inspect(id) !== null || app.inspect(id, full) !== null)
                throw Error("Unexpected inbox target");
        }
        // Check the entire public shape, including any extra fields or DOM references.
        function exact(value, expected, path) {
            if (typeof expected !== "object") {
                if (value !== expected) throw Error("Incorrect inbox inspection at " + path);
                return;
            }
            if (!value || Object.getPrototypeOf(value) !== Object.prototype ||
                Reflect.ownKeys(value).length !== Object.keys(expected).length)
                throw Error("Unexpected inbox snapshot fields at " + path);
            for (const [key, child] of Object.entries(expected))
                exact(value[key], child, path + "." + key);
        }
        function check(el, options) {
            const id = el.dataset.gpuiId;
            const expected = {
                id, action:el.dataset.gpuiAction, disabled:el.matches(":disabled"),
                focused:document.activeElement === el
            };
            if (el.hasAttribute("aria-pressed"))
                expected.pressed = el.getAttribute("aria-pressed") === "true";
            if (options?.bounds) {
                const {x,y,width,height} = el.getBoundingClientRect();
                expected.bounds = {x,y,width,height};
            }
            if (options?.colors) {
                const {color,backgroundColor} = getComputedStyle(el);
                expected.colors = {color,backgroundColor};
            }
            const snapshot = options ? app.inspect(id, options) : app.inspect(id);
            exact(snapshot, expected, id);
            return snapshot;
        }
        try {
            for (const id of [null, undefined, 0, {}, [rowId], "", "team", "a", "toggle:a",
                              "other:toggle:a", "team:toggle:c", "team:toggle:", "team:all:a",
                              "team:retry", "team:toggle:a]"])
                missing(id);
            const rect = Element.prototype.getBoundingClientRect;
            const style = window.getComputedStyle;
            try {
                Element.prototype.getBoundingClientRect = window.getComputedStyle = () => {
                    throw Error("Unexpected layout or style read during default inspection");
                };
                for (const button of app.root.querySelectorAll("button")) check(button);
            } finally {
                Element.prototype.getBoundingClientRect = rect;
                window.getComputedStyle = style;
            }
            const stale = action("toggle");
            stale.dataset.gpuiId = "team:toggle:other";
            missing(rowId);
            missing(stale.dataset.gpuiId);
            stale.dataset.gpuiId = rowId;
            host.setAttribute("aria-hidden", "true");
            missing("team:all");
            host.removeAttribute("aria-hidden");
            const list = stale.closest("ul");
            const row = stale.parentNode;
            list.append(row);
            missing(rowId);
            stale.click();
            list.prepend(row);
            if (app.inspect(rowId).pressed) throw Error("Moved row accepted a click");
            const original = check(stale, full);
            stale.focus();
            stale.click();
            const current = check(stale);
            if (!current.focused || !current.pressed || original.focused || original.pressed)
                throw Error("Inbox focus or pressed snapshot changed incorrectly");
            check(stale, {bounds:true});
            stale.style.color = "rgb(23, 45, 67)";
            stale.style.backgroundColor = "rgb(89, 12, 34)";
            check(stale, {colors:true});
            check(stale, full);
            host.disabled = true;
            check(stale);
            host.disabled = false;
            for (const attr of ["hidden", "inert"]) {
                host[attr] = true;
                missing(rowId);
                host[attr] = false;
            }
            const modal = document.body.appendChild(document.createElement("dialog"));
            try {
                modal.showModal();
                missing(rowId);
                stale.click();
                modal.blur();
                missing(rowId);
                stale.click();
                modal.close();
                if (!check(stale).pressed) throw Error("Background action during modal");
            } finally { modal.remove(); }
            action("next").click();
            app.root.append(stale);
            missing(rowId);
            stale.remove();
            check(action("toggle"), full);
            check(action("next"));
            action("prev").click();
            const fresh = action("toggle");
            fresh.before(stale);
            fresh.focus();
            check(fresh, full);
            stale.remove();
            action("unread").click();
            missing("team:prev");
            missing("team:next");
            missing(rowId);
            check(action("unread"));
            action("mark-all").click();
            check(action("mark-all"));
            missing("team:toggle:c");

            const old = app;
            app = mount();
            if (old.inspect(rowId) !== null || old.inspect("team:all", full) !== null)
                throw Error("Old inbox inspected a replacement");
            check(action("toggle"), full);
            app.destroy();
            missing(rowId);
            missing("team:all");
            const box = host.appendChild(document.createElement("div"));
            const shadow = box.attachShadow({mode:"open"});
            app = mountInbox(shadow, {id:"team", items});
            const inner = action("toggle");
            inner.focus();
            if (!app.inspect(rowId).focused) throw Error("Shadow focus lost");
            box.inert = true;
            missing(rowId);
            inner.click();
            box.inert = false;
            if (app.inspect(rowId).pressed) throw Error("Inert shadow click");
            host.hidden = true;
            missing(rowId);
        } finally {
            app.destroy();
            host.remove();
        }
    }""")
