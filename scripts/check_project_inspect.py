"""Inspect project controls synchronously, including keyed cards across page changes."""


def check_project_inspect(page):
    page.evaluate("""async () => {
        const {mountProjects} = await import("./projects.js");
        const host = document.body.appendChild(document.createElement("fieldset"));
        host.className = "gk";
        const projects = Array.from("abc", key => ({
            key, name:"Private name " + key, status:key === "a" ? "paused" : "active"
        }));
        let opens = 0;
        const mount = pageSize => mountProjects(host, {
            id:"work", projects, pageSize, onOpen() { opens++; }
        });
        let app = mount(2);
        const full = {bounds:true, colors:true};
        const control = key => app.root.querySelector('[data-gpui-id="work:' + key + '"]');
        function missing(id) {
            if (app.inspect(id) !== null || app.inspect(id, full) !== null)
                throw Error("Unavailable project control returned a snapshot");
        }
        // Reject extra properties, including non-enumerable references or private drafts.
        function exact(actual, expected, path) {
            if (typeof expected !== "object") {
                if (actual !== expected) throw Error("Incorrect project state at " + path);
                return;
            }
            if (!actual || Object.getPrototypeOf(actual) !== Object.prototype ||
                Reflect.ownKeys(actual).length !== Object.keys(expected).length)
                throw Error("Unexpected project snapshot fields at " + path);
            for (const [key, value] of Object.entries(expected))
                exact(actual[key], value, path + "." + key);
        }
        function check(key, options) {
            const el = control(key);
            const id = "work:" + key;
            const expected = {
                id, action:el.dataset.gpuiAction, disabled:el.matches(":disabled"),
                focused:el.getRootNode().activeElement === el
            };
            if (el.hasAttribute("aria-pressed"))
                expected.pressed = el.getAttribute("aria-pressed") === "true";
            if (el.matches("select")) expected.index = el.selectedIndex;
            if (options?.bounds) {
                const {x,y,width,height} = el.getBoundingClientRect();
                expected.bounds = {x,y,width,height};
            }
            if (options?.colors) {
                const {color,backgroundColor} = getComputedStyle(el);
                expected.colors = {color,backgroundColor};
            }
            const result = app.inspect(id, options);
            exact(result, expected, id);
            return result;
        }
        function change(key, value) {
            const el = control(key);
            el.value = value;
            el.dispatchEvent(new Event(el.matches("input") ? "input" : "change", {bubbles:true}));
            check(key);
        }
        try {
            for (const id of [null, undefined, 0, {}, ["work:search"], "", "work", "open:a",
                              "other:open:a", "work:open:", "work:pin:c", "work:open:a]",
                              "work:reset", "work:unknown"]) missing(id);
            const rect = Element.prototype.getBoundingClientRect;
            const style = window.getComputedStyle;
            try {
                Element.prototype.getBoundingClientRect = window.getComputedStyle = () => {
                    throw Error("Default project inspection read layout or style");
                };
                for (const key of ["search","status","sort","grid","list","page","jump",
                                    "previous","next","previous-end","next-end","open:a","pin:b"])
                    check(key);
            } finally {
                Element.prototype.getBoundingClientRect = rect;
                window.getComputedStyle = style;
            }
            control("list").click();
            check("grid");
            const grid = control("grid"), modes = grid.parentNode;
            app.root.append(grid);
            missing("work:grid");
            modes.prepend(grid);
            check("grid");
            check("list", full);
            change("page", "private draft");
            control("jump").click();
            check("page", full);
            const cards = app.root.querySelector("ul");
            const stale = control("open:a").parentElement;
            control("next-end").click();
            check("next");
            check("previous-end");
            if (!check("open:c").focused) throw Error("Lost project page focus");
            cards.prepend(stale);
            missing("work:open:a");
            missing("work:pin:a");
            stale.querySelector("button").click();
            stale.remove();
            control("previous").click();
            const fresh = control("open:a");
            if (fresh === stale.firstElementChild) throw Error("Reused discarded project control");
            const row = fresh.parentElement;
            row.replaceWith(stale);
            missing("work:open:a");
            stale.firstElementChild.click();
            stale.replaceWith(row);
            cards.append(row);
            missing("work:open:a");
            missing("work:pin:a");
            fresh.click();
            cards.prepend(row);
            fresh.dataset.gpuiAction = "pin";
            missing("work:open:a");
            fresh.dataset.gpuiAction = "open";
            fresh.focus();
            cards.append(stale);
            if (!check("open:a", full).focused || opens) throw Error("Stale or moved project accepted");
            stale.remove();
            const pin = control("pin:b");
            const before = check("pin:b", full);
            pin.click();
            const after = check("pin:b", {bounds:true});
            if (!after.focused || !after.pressed || before.pressed || before.focused)
                throw Error("Incorrect pin snapshots");
            pin.style.color = "rgb(23, 45, 67)";
            check("pin:b", {colors:true});
            host.disabled = true;
            check("pin:b");
            check("search");
            host.disabled = false;
            const modal = document.body.appendChild(document.createElement("dialog"));
            try {
                const shell = modal.appendChild(document.createElement("div"));
                const shadowInput = shell.attachShadow({mode:"open"}).appendChild(document.createElement("input"));
                modal.showModal();
                shadowInput.focus();
                if (document.activeElement !== shell) throw Error("Modal focus missed shadow tree");
                missing("work:open:b");
                missing("work:search");
                control("open:b").click();
                if (opens) throw Error("Background project opened");
            } finally { modal.remove(); }
            change("status", "paused");
            missing("work:pin:b");
            missing("work:next-end");
            check("page");
            check("jump");
            change("search", "private query");
            missing("work:open:a");
            check("reset");
            control("reset").click();
            check("search");
            check("open:b");

            const old = app;
            app = mount();
            if (old.inspect("work:open:b") !== null || old.inspect("work:search", full) !== null)
                throw Error("Expired projects mount inspected replacement");
            missing("work:page");
            change("sort", "name");
            change("search", "name b");
            missing("work:pin:a");
            check("open:b", full);
            app.destroy();
            missing("work:search");
            missing("work:open:b");

            const box = host.appendChild(document.createElement("div"));
            app = mountProjects(box.attachShadow({mode:"open"}), {
                id:"work", projects, onOpen() { opens++; }
            });
            control("open:b").focus();
            if (!check("open:b").focused) throw Error("Lost shadow focus");
            for (const attr of ["hidden","inert","aria-hidden"]) {
                host.setAttribute(attr, "true");
                missing("work:open:b");
                missing("work:status");
                control("open:b").click();
                host.removeAttribute(attr);
            }
            if (opens) throw Error("Unavailable project opened");
        } finally {
            app.destroy();
            host.remove();
        }
    }""")
