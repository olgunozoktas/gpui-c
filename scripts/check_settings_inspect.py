"""Check synchronous, content-free settings inspection across saves and teardown."""


def check_settings_inspect(page):
    page.evaluate("""async () => {
        const {mountSettings} = await import("./settings.js");
        const host = document.body.appendChild(document.createElement("fieldset"));
        host.className = "gk";
        let settle;
        const app = mountSettings(host, {onSave:() => new Promise(resolve => settle = resolve)});
        const other = mountSettings(host);
        const id = app.root.dataset.gpuiId;
        const part = key => app.root.querySelector('[data-gpui-part="' + key + '"]');
        const name = part("name"), mode = part("appearance"), notify = part("notifications");
        const save = part("save"), status = part("status");
        const full = {bounds:true, colors:true};
        function missing(...ids) {
            for (const key of ids)
                if (app.inspect(key) !== null || app.inspect(key, full) !== null)
                    throw Error("Unavailable settings control inspected");
        }
        // Check every field without echoing private values on failure.
        function exact(actual, expected, path) {
            if (typeof expected !== "object") {
                if (actual !== expected) throw Error("Wrong settings state at " + path);
                return;
            }
            if (!actual || Object.getPrototypeOf(actual) !== Object.prototype ||
                Reflect.ownKeys(actual).length !== Object.keys(expected).length)
                throw Error("Unexpected settings fields at " + path);
            for (const [key,value] of Object.entries(expected)) exact(actual[key], value, path + "." + key);
        }
        function check(phase, options) {
            for (const el of [name, mode, notify, save, part("discard"), status]) {
                const id = el.dataset.gpuiId;
                const expected = {
                    id, action:el.dataset.gpuiAction, phase, disabled:el.matches(":disabled"),
                    focused:el.getRootNode().activeElement === el, invalid:el === name && phase === "invalid"
                };
                if (el === mode) expected.index = mode.selectedIndex;
                if (el === notify) expected.checked = notify.checked;
                if (options?.bounds) {
                    const {x,y,width,height} = el.getBoundingClientRect();
                    expected.bounds = {x,y,width,height};
                }
                if (options?.colors) {
                    const {color,backgroundColor} = getComputedStyle(el);
                    expected.colors = {color,backgroundColor};
                }
                exact(app.inspect(id, options), expected, id);
            }
        }
        function edit(value) {
            name.value = value;
            name.dispatchEvent(new Event("input", {bubbles:true}));
        }
        try {
            missing(null, undefined, 0, {}, [name.id], id, "name", id + "-error", other.root.querySelector("input").id);
            name.setAttribute("aria-pressed", "true");
            check("clean", full);
            const rect = Element.prototype.getBoundingClientRect, style = window.getComputedStyle;
            try {
                Element.prototype.getBoundingClientRect = window.getComputedStyle = () => {
                    throw Error("Unexpected layout or style read during settings inspection");
                };
                check("clean");
            } finally {
                Element.prototype.getBoundingClientRect = rect;
                window.getComputedStyle = style;
            }
            notify.click();
            mode.selectedIndex = 2;
            check("dirty", {bounds:true});
            part("discard").click();
            check("clean");
            edit(" ");
            save.click();
            check("invalid");
            edit("Private workspace draft");
            check("dirty");
            save.click();
            check("saving", full);
            settle(false);
            await Promise.resolve();
            check("rejected", {colors:true});
            save.click();
            check("saving");
            settle(true);
            await Promise.resolve();
            check("saved");

            const clone = name.cloneNode(true);
            name.replaceWith(clone);
            missing(name.id);
            clone.replaceWith(name);
            name.dataset.gpuiAction = "focus";
            missing(name.id);
            name.dataset.gpuiAction = "set";
            host.disabled = true;
            check("saved");
            host.disabled = false;
            host.inert = true;
            missing(name.id);
            host.inert = false;
            const modal = host.appendChild(document.createElement("dialog"));
            try {
                modal.showModal();
                missing(name.id, save.dataset.gpuiId);
            } finally { modal.remove(); }
            notify.click();
            save.click();
            check("saving");
            app.destroy();
            host.append(app.root);
            settle(true);
            await Promise.resolve();
            missing(name.id, save.dataset.gpuiId);
        } finally {
            app.destroy();
            other.destroy();
            host.remove();
        }
    }""")
