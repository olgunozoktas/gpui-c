"""Check the legacy scale entry point alongside independent rating and range mounts."""


def check_scale_modules(page):
    page.evaluate("""async () => {
        const {mountRating} = await import("./rating.js");
        const {mountRangeSlider} = await import("./range-slider.js");
        const legacy = await import("./scales.js");
        const {connectControls} = await import("./agent.js");
        function check(ok, message) {
            if (!ok) throw Error("Scale modules: " + message);
        }
        check(legacy.mountRating === mountRating && legacy.mountRangeSlider === mountRangeSlider,
            "legacy imports do not re-export the individual factories");
        const form = document.body.appendChild(document.createElement("form"));
        form.className = "gk";
        const host = () => form.appendChild(document.createElement("div"));
        const plain = host(), pair = host(), singles = host();
        const field = plain.appendChild(document.createElement("input"));
        field.type = "checkbox";
        const binding = connectControls(plain);
        const tick = () => new Promise(resolve => setTimeout(resolve, 0));
        const state = el => JSON.parse(el.dataset.gpuiState);
        const id = el => el.dataset.gpuiId;
        const choices = el => [...el.querySelectorAll("input[type=radio]")];
        const lower = el => el.querySelector('[data-gpui-part="lower"]');
        const changes = [];
        let both, rating, range;
        try {
            both = legacy.mountScales(pair);
            rating = mountRating(singles, {scope:"extra-rating", value:1,
                onChange:({value}) => changes.push(value)});
            range = mountRangeSlider(singles, {scope:"extra-range", lower:10, upper:90,
                onChange:({lower}) => changes.push(lower)});
            const stars = pair.querySelector('[data-gpui-scope="rating"]');
            const slider = pair.querySelector('[data-gpui-scope="range-slider"]');
            const inputs = [...form.querySelectorAll("input")];
            check(pair.childElementCount === 2 && choices(stars).length === 5 &&
                slider.querySelectorAll("input[type=range]").length === 2,
                "legacy mount did not produce both controls");
            check(inputs.length === 15 && inputs.every(id) && new Set(inputs.map(id)).size === inputs.length,
                "missing or duplicate control identities");
            const oldRadio = choices(stars)[2], oldLow = lower(slider);
            const extraRadio = choices(rating.root)[4], extraLow = lower(range.root);
            check(oldRadio.name !== extraRadio.name, "shared native radio group");
            check(state(stars).value === 4 && state(slider).lower === 25 && state(slider).upper === 75 &&
                state(rating.root).value === 1 && state(range.root).lower === 10 &&
                state(range.root).upper === 90, "wrong initial values");
            oldRadio.click();
            oldLow.value = "33";
            oldLow.dispatchEvent(new Event("input", {bubbles:true}));
            check(state(stars).value === 3 && state(slider).lower === 33 &&
                choices(rating.root)[0].checked && extraLow.valueAsNumber === 10 && !changes.length,
                "legacy edits crossed into standalone mounts");
            check(rating.select(id(extraRadio)) && range.setValue(id(extraLow), 40) &&
                oldRadio.checked && state(slider).lower === 33 && changes.join() === "5,40",
                "standalone edits crossed into legacy mounts");

            both.destroy();
            check(!pair.childElementCount && !oldRadio.isConnected && !oldLow.isConnected,
                "legacy cleanup left controls mounted");
            choices(stars)[1].click();
            oldLow.value = "1";
            oldLow.dispatchEvent(new Event("input", {bubbles:true}));
            check(state(stars).value === 3 && state(slider).lower === 33, "disposed legacy handler ran");
            field.click();
            check(state(field).checked, "generic binding stopped after legacy cleanup");
            form.reset();
            await tick();
            check(state(rating.root).value === 1 && state(range.root).lower === 10 &&
                !state(field).checked && changes.join() === "5,40", "shared reset routing lost a mount");

            rating.destroy();
            check(range.setValue(id(extraLow), 35) && state(range.root).lower === 35,
                "rating disposal disabled the separate range");
            binding.destroy();
            field.click();
            check(field.checked && !state(field).checked, "generic binding remained active after destroy");
            form.reset();
            await tick();
            check(state(range.root).lower === 10 && changes.join() === "5,40,35",
                "generic disposal broke scale reset routing");
            range.destroy();
            check(!singles.childElementCount, "standalone cleanup left controls mounted");
            both = legacy.mountScales(pair);
            check(choices(pair)[3].checked && lower(pair).valueAsNumber === 25,
                "legacy remount inherited stale values");
        } finally {
            both?.destroy();
            rating?.destroy();
            range?.destroy();
            binding.destroy();
            form.remove();
        }
    }""")
