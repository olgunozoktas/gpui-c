"""Exercise portable range thumb inspection, writes and stale control rejection."""


def check_range_agent(page):
    page.evaluate("""async () => {
        const {mountRangeSlider} = await import("./scales.js");
        const host = document.body.appendChild(document.createElement("fieldset"));
        host.className = "gk";
        const changes = [];
        const app = mountRangeSlider(host, {
            scope:"agent-range", min:-10, max:90, lower:15, upper:65,
            onChange(state) {
                changes.push({...state});
                // A subscriber can inspect both effective limits before the setter returns.
                check(state.lower, state.upper);
            }
        });
        const other = mountRangeSlider(host, {scope:"other-range"});
        const low = app.root.querySelector('[data-gpui-part="lower"]');
        const high = app.root.querySelector('[data-gpui-part="upper"]');
        const left = low.dataset.gpuiId, right = high.dataset.gpuiId;
        function assert(ok, message) {
            if (!ok) throw Error(message);
        }
        function check(lower, upper) {
            const state = JSON.parse(app.root.dataset.gpuiState);
            assert(state.min === -10 && state.max === 90 && state.lower === lower && state.upper === upper,
                "Wrong published range");
            assert(low.getAttribute("aria-valuemax") === String(upper) &&
                high.getAttribute("aria-valuemin") === String(lower), "Stale accessible bounds");
            for (const [el,id,min,max,value] of [[low,left,-10,upper,lower], [high,right,lower,90,upper]]) {
                const info = app.inspect(id);
                assert(info?.id === id && info.action === "set" && info.disabled === false &&
                    info.focused === (document.activeElement === el) && info.min === min &&
                    info.max === max && info.value === value, "Incorrect snapshot for " + id);
                assert(!("bounds" in info) && !("colors" in info), "Unexpected default inspection cost");
                assert(el.valueAsNumber === value && el.dataset.gpuiId === id &&
                    el.dataset.gpuiAction === "set" && JSON.parse(el.dataset.gpuiActions).includes("set") &&
                    JSON.parse(el.dataset.gpuiState).value === value, "Stale thumb metadata for " + id);
            }
        }
        function unavailable(id, value) {
            assert(app.inspect(id) === null && app.setValue(id, value) === false, "Stale control available");
        }
        function write(id, value, lower, upper) {
            const count = changes.length;
            assert(app.setValue(id, value) === true, "Valid range edit rejected");
            check(lower, upper);
            const event = changes.at(-1);
            assert(changes.length === count + 1 && event.min === -10 && event.max === 90 &&
                event.lower === lower && event.upper === upper, "Incorrect range callback");
        }
        try {
            assert(left && right && left !== right, "Missing distinct thumb IDs");
            check(15,65);
            for (const el of [low, high]) {
                el.focus();
                assert(document.activeElement === el, "Thumb not focusable");
                check(15,65);
                const info = app.inspect(el.dataset.gpuiId, {bounds:true, colors:true});
                const rect = el.getBoundingClientRect(), style = getComputedStyle(el);
                assert(["x","y","width","height"].every(k => info.bounds[k] === rect[k]) &&
                    info.colors.color === style.color && info.colors.backgroundColor === style.backgroundColor,
                    "Incorrect optional thumb geometry or colors");
            }
            const foreign = other.root.querySelector("input").dataset.gpuiId;
            for (const id of [null, undefined, "", "missing", foreign, app.root.dataset.gpuiId])
                unavailable(id, 40);
            assert(other.inspect(left) === null && other.setValue(left, 40) === false, "Cross-mount write");
            for (const value of [NaN, Infinity, -Infinity, 32.5, "40", null, undefined, true, {}, [40]])
                assert(app.setValue(left, value) === false, "Invalid range value accepted");
            for (const [id,value] of [[left,-11],[right,91],[left,66],[right,14]])
                assert(app.setValue(id, value) === false, "Out-of-bounds or crossing edit accepted");
            host.disabled = true;
            assert(app.inspect(left)?.disabled === true && app.setValue(left, 20) === false,
                "Disabled fieldset permitted edit");
            host.disabled = false;
            high.disabled = true;
            assert(app.inspect(right)?.disabled === true && app.setValue(right, 50) === false,
                "Disabled thumb permitted edit");
            high.disabled = false;
            host.hidden = true;
            unavailable(left, 20);
            host.hidden = false;
            low.hidden = true;
            unavailable(left, 20);
            low.hidden = false;
            const clone = low.cloneNode(true);
            low.replaceWith(clone);
            unavailable(left, 20);
            clone.replaceWith(low);
            check(15,65);
            assert(changes.length === 0, "Rejected edits fired callbacks");
            write(left, 65, 65, 65);
            assert(app.setValue(right, 64) === false, "Coincident thumbs crossed");
            assert(app.setValue(left, 65) === true && changes.length === 1, "Repeated value notified");
            write(right, 90, 65, 90);
            write(left, -10, -10, 90);
            write(right, -10, -10, -10);
            app.destroy();
            host.append(app.root);
            unavailable(left, -10);
            unavailable(right, 50);
            assert(changes.length === 4, "Disposed range notified");
        } finally {
            app.destroy();
            other.destroy();
            host.remove();
        }
    }""")
