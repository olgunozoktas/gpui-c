"""Check live calendar inspection, cursor ownership and rejected day events."""


def check_period_inspect(page):
    page.evaluate("""async () => {
        const {mountDateRangePicker} = await import("./period.js");
        const host = document.body.appendChild(document.createElement("fieldset"));
        host.className = "gk";
        const changes = [];
        const picker = mountDateRangePicker(host, {month:"2024-02", onChange:v => changes.push(v)});
        const other = mountDateRangePicker(host, {month:"2024-02"});
        const {root, inspect} = picker;
        const id = el => el.dataset.gpuiId;
        const day = date => root.querySelector('[data-date="' + date + '"]');
        const part = name => root.querySelector('[data-gpui-part="' + name + '"]');
        const grid = part("days");
        const full = {bounds:true, colors:true};
        function check(ok, message) {
            if (!ok) throw Error("Calendar: " + message);
        }
        function snapshot(el, phase, pressed, options) {
            const result = inspect(id(el), options);
            const expected = {
                id:id(el), action:el.dataset.gpuiAction, disabled:el.matches(":disabled"),
                focused:document.activeElement === el, phase
            };
            if (pressed !== undefined) {
                expected.pressed = pressed;
                check(el.getAttribute("aria-pressed") === String(pressed) &&
                    JSON.parse(el.dataset.gpuiState).pressed === pressed, "pressed state mismatch");
            }
            if (options?.bounds) {
                const {x,y,width,height} = el.getBoundingClientRect();
                expected.bounds = {x,y,width,height};
            }
            if (options?.colors) {
                const {color,backgroundColor} = getComputedStyle(el);
                expected.colors = {color,backgroundColor};
            }
            check(result && Reflect.ownKeys(result).length === Object.keys(expected).length &&
                Object.entries(expected).every(([key, value]) => typeof value === "object"
                    ? Object.entries(value).every(([k,v]) => result[key]?.[k] === v)
                    : result[key] === value), "unexpected snapshot for " + el.dataset.gpuiPart);
        }
        function missing(key) {
            check(inspect(key) === null && inspect(key, full) === null, "unavailable control resolved");
        }
        function arrow(el) {
            return el.dispatchEvent(new KeyboardEvent("keydown",
                {key:"ArrowRight", bubbles:true, cancelable:true}));
        }
        function reject(el) {
            const before = JSON.stringify(picker.value), count = changes.length;
            const focus = document.activeElement, cursor = grid.querySelector("[tabindex='0']");
            el.dispatchEvent(new MouseEvent("click", {bubbles:true}));
            check(arrow(el) && changes.length === count && JSON.stringify(picker.value) === before &&
                document.activeElement === focus && grid.querySelector("[tabindex='0']") === cursor,
                "unavailable day changed selection, focus or cursor");
        }
        function focused(el) {
            check(document.activeElement === el && inspect(id(el))?.focused &&
                el.getAttribute("tabindex") === "0" &&
                Array.from(grid.querySelectorAll('button')).filter(day => day.tabIndex === 0).length === 1,
                "expected exactly one focused day tab stop");
        }
        try {
            const leap = day("2024-02-29"), leapId = id(leap);
            const foreign = other.root.querySelector('[data-date="2024-02-29"]');
            for (const key of [null, undefined, {}, 0, [leapId], "", id(root), id(foreign), leapId + "-old"])
                missing(key);
            check(other.inspect(leapId) === null && other.inspect(id(foreign))?.pressed === false,
                "mixed calendar identities");
            for (const name of ["previous", "next", "week", "month", "reset"])
                snapshot(part(name), "start");
            snapshot(leap, "start", false, full);

            const clone = leap.cloneNode(true);
            leap.replaceWith(clone);
            missing(leapId);
            reject(clone);
            clone.replaceWith(leap);
            const wrapper = grid.appendChild(document.createElement("div"));
            wrapper.append(leap);
            missing(leapId);
            reject(leap);
            wrapper.replaceWith(leap);
            for (const [key, value] of [["date", "2024-02-28"], ["gpuiId", "changed"], ["gpuiAction", "next"]]) {
                const saved = leap.dataset[key];
                leap.dataset[key] = value;
                missing(leapId);
                reject(leap);
                leap.dataset[key] = saved;
            }
            for (const target of [leap, host]) {
                target.disabled = true;
                snapshot(leap, "start", false);
                reject(leap);
                target.disabled = false;
            }
            for (const [target, key] of [[leap,"hidden"], [grid,"inert"], [host,"hidden"]]) {
                target[key] = true;
                missing(leapId);
                reject(leap);
                target[key] = false;
            }

            const modal = document.body.appendChild(document.createElement("dialog"));
            try {
                modal.showModal();
                missing(leapId);
                reject(leap);
            } finally { modal.remove(); }

            const lower = document.body.appendChild(document.createElement("dialog"));
            const upper = document.body.appendChild(document.createElement("dialog"));
            try {
                lower.append(host);
                const top = mountDateRangePicker(upper, {month:"2024-02"});
                try {
                    const first = upper.querySelector("[data-date]");
                    lower.showModal();
                    upper.showModal();
                    first.focus();
                    missing(leapId);
                    check(top.inspect(id(first))?.focused, "missing top modal focus");
                    first.blur();
                    check(document.activeElement === document.body, "expected modal focus loss");
                    missing(leapId);
                    reject(leap);
                    check(top.inspect(id(first)) === null, "guessed modal order");
                    first.focus();
                    check(top.inspect(id(first))?.focused, "refocused modal unavailable");
                    first.dispatchEvent(new KeyboardEvent("keydown", {key:"PageDown", bubbles:true}));
                    const changed = upper.querySelector("[data-date]");
                    check(changed.dataset.date === "2024-03-01" && top.inspect(id(changed))?.focused,
                        "lost top modal focus during paging");
                    upper.close();
                    leap.focus();
                    leap.blur();
                    snapshot(leap, "start", false);
                } finally { top.destroy(); }
            } finally {
                document.body.append(host);
                upper.remove();
                lower.remove();
            }

            const before = day("2024-02-28");
            before.focus();
            check(!arrow(before), "arrow key ignored");
            focused(leap);
            leap.click();
            snapshot(leap, "end", true, {bounds:true});
            snapshot(part("reset"), "end");
            check(!arrow(leap), "month rollover ignored");
            const march = day("2024-03-01");
            focused(march);
            missing(leapId);
            grid.append(leap);
            missing(leapId);
            reject(leap);
            leap.remove();
            day("2024-03-02").click();
            snapshot(march, "complete", true, {colors:true});
            snapshot(day("2024-03-03"), "complete", false);
            check(changes.length === 2 && changes[0].start === "2024-02-29" && changes[0].end === null &&
                changes[1].end === "2024-03-02", "unexpected range callbacks");
            part("previous").click();
            const current = day("2024-02-29");
            check(current !== leap && id(current) === leapId, "day identity changed on return");
            // The old day now has a valid ID again, but must never receive actions.
            current.replaceWith(leap);
            missing(leapId);
            reject(leap);
            leap.replaceWith(current);
            snapshot(current, "complete", true);
            part("reset").focus();
            part("reset").click();
            focused(day("2024-02-02"));
            snapshot(current, "start", false);
            // Programmatic focus can differ from the roving cursor. Page from the focused date.
            function pageFrom(date, key, expected) {
                const source = day(date);
                const oldId = id(source);
                check(source.tabIndex === -1, "paging fixture already at cursor");
                source.focus();
                check(document.activeElement === source, "programmatic focus failed");
                check(!source.dispatchEvent(new KeyboardEvent("keydown", {key, bubbles:true, cancelable:true})),
                    "paging key ignored");
                missing(oldId);
                check(!source.isConnected, "previous month retained");
                focused(day(expected));
            }
            const count = changes.length;
            pageFrom("2024-02-17", "PageUp", "2024-01-17");
            missing(leapId);
            pageFrom("2024-01-31", "PageDown", "2024-02-29");
            check(changes.length === count, "paging changed selection");
            snapshot(day("2024-02-29"), "start", false);
            const altered = day("2024-02-15"), real = day("2024-02-16");
            altered.dataset.date = real.dataset.date;
            real.focus();
            real.click();
            focused(real);
            check(altered.getAttribute("aria-pressed") === "false", "copied date selected");
            altered.dataset.date = "2024-02-15";
            const next = part("next");
            const februaryEnd = day("2024-02-29");
            februaryEnd.focus();
            const errors = [];
            const capture = e => errors.push(e.message);
            window.addEventListener("error", capture);
            try {
                februaryEnd.addEventListener("blur", () => picker.destroy(), {once:true});
                arrow(februaryEnd);
                check(!errors.length && !root.isConnected, "teardown during rollover");
            } finally { window.removeEventListener("error", capture); }
            picker.destroy();
            missing(leapId);
            missing(id(next));
            reject(current);
            check(other.inspect(id(foreign))?.phase === "start" && other.value.start === null,
                "second calendar affected by first calendar teardown");
        } finally {
            if (root.isConnected) picker.destroy();
            other.destroy();
            host.remove();
        }
    }""")
