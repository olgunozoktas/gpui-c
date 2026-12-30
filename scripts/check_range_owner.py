"""Check native reset ownership when a mounted range changes forms."""


def check_range_owner(page):
    page.evaluate("""async () => {
        const {mountRangeSlider} = await import("./scales.js");
        const area = document.body.appendChild(document.createElement("div"));
        area.className = "gk";
        const first = area.appendChild(document.createElement("form"));
        const second = area.appendChild(document.createElement("form"));
        const tick = () => new Promise(resolve => setTimeout(resolve, 0));
        const state = el => JSON.parse(el.dataset.gpuiState);
        function edit(input, value) {
            input.value = value;
            input.dispatchEvent(new Event("input", {bubbles:true}));
        }
        async function exercise(detached) {
            const host = document.createElement("div");
            if (!detached) first.append(host);
            const changes = [];
            const app = mountRangeSlider(host, {
                scope:"owner-range", lower:17, upper:68,
                onChange:({lower, upper}) => changes.push([lower, upper])
            });
            const {root} = app;
            const [low, high] = root.querySelectorAll("input");
            const output = root.querySelector("output");
            const ids = [low.dataset.gpuiId, high.dataset.gpuiId];
            function verify(owner, lower, upper, calls, stage) {
                if (low.form !== owner || high.form !== owner || output.form !== owner ||
                    low.dataset.gpuiId !== ids[0] || high.dataset.gpuiId !== ids[1] ||
                    low.valueAsNumber !== lower || high.valueAsNumber !== upper ||
                    state(low).value !== lower || state(high).value !== upper ||
                    state(root).lower !== lower || state(root).upper !== upper ||
                    low.getAttribute("aria-valuemax") !== String(upper) ||
                    high.getAttribute("aria-valuemin") !== String(lower) ||
                    output.value !== lower + " – " + upper || changes.length !== calls)
                    throw Error("Range ownership mismatch at " + stage + ", detached=" + detached);
            }
            try {
                if (detached) first.append(host);
                edit(high, 91);
                edit(low, 46);
                verify(first, 46, 91, 2, "initial edits");
                second.append(host);
                first.reset();
                await tick();
                verify(second, 46, 91, 2, "former owner reset");
                second.addEventListener("reset", event => event.preventDefault(), {once:true});
                second.reset();
                await tick();
                verify(second, 46, 91, 2, "canceled reset");

                // The incoming low value must clamp against the restored maximum, not 91.
                second.reset();
                edit(low, 80);
                verify(second, 68, 68, 3, "synchronous edit");
                await tick();
                verify(second, 68, 68, 3, "deferred reconciliation");
                if (JSON.stringify(changes) !== "[[17,91],[46,91],[68,68]]")
                    throw Error("Unexpected callback after a native reset");

                // The browser has already restored the controls by the time reset returns.
                second.reset();
                first.append(host);
                first.addEventListener("reset", event => event.preventDefault(), {once:true});
                first.reset();
                await tick();
                verify(first, 17, 68, 3, "move before pending reset settles");
                edit(low, 38);
                first.reset();
                // A later canceled reset cannot undo the preceding native reset.
                first.addEventListener("reset", e => e.preventDefault(), {once:true});
                first.reset();
                await tick();
                verify(first, 17, 68, 4, "accepted then canceled reset on the first form");

                // A queued reset must not republish or reactivate a destroyed instance.
                edit(high, 75);
                first.reset();
                app.destroy();
                const snapshot = root.dataset.gpuiState;
                edit(low, 29);
                await tick();
                if (root.isConnected || changes.length !== 5 || root.dataset.gpuiState !== snapshot)
                    throw Error("Stale range work after disposal");
            } finally {
                app.destroy();
                host.remove();
            }
        }
        try {
            await exercise(false);
            await exercise(true);
        } finally {
            area.remove();
        }
    }""")
