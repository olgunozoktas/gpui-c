"""Exercise the portable split layout with a real keyboard and pointer."""
import re

from playwright.sync_api import expect


def check_split(page):
    viewport = page.viewport_size
    fixture = page.evaluate_handle("""async () => {
        const {mountSplitLayout} = await import("./shell.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.className = "gk";
        host.id = "split-test";
        host.style.width = "1002px";
        const app = mountSplitLayout(host, {resizable:true});
        const fixed = mountSplitLayout(host);
        const other = mountSplitLayout(host, {resizable:true, title:""});
        const divider = app.root.querySelector('[role="separator"]');
        return {host, app, fixed, other, divider};
    }""")
    host = page.locator("#split-test")
    split = host.locator('[data-gpui-scope="split-layout"]').first
    divider = split.get_by_role("separator")

    def ratio(value):
        expect(divider).to_have_attribute("aria-valuenow", str(value))
        assert fixture.evaluate("""({app, divider}, value) => {
            const id = divider.dataset.gpuiId;
            const state = app.inspect(id, {bounds:true});
            const rect = divider.getBoundingClientRect();
            const left = app.aside.getBoundingClientRect(), right = app.main.getBoundingClientRect();
            return JSON.parse(divider.dataset.gpuiState).valuenow === String(value) &&
                state?.ratio === value && state.action === divider.dataset.gpuiAction &&
                state.focused === (document.activeElement === divider) && !state.disabled &&
                ["x","y","width","height"].every(k => state.bounds[k] === rect[k]) &&
                Math.abs(left.top - right.top) < 1 &&
                Math.abs(100 * left.width / (left.width + right.width) - value) < 0.2;
        }""", value), f"Incorrect split geometry or inspection at {value}%"

    try:
        page.set_viewport_size({"width": 1280, "height": 900})
        expect(divider).to_be_visible()
        expect(divider).to_have_accessible_name(re.compile(r"\S"))
        for key, value in [("orientation", "vertical"), ("valuemin", "30"), ("valuemax", "60")]:
            expect(divider).to_have_attribute("aria-" + key, value)
        assert fixture.evaluate("""({app, fixed, other, divider}) => {
            const second = other.root.querySelector('[role="separator"]');
            const id = divider.dataset.gpuiId;
            return id && second.getAttribute("aria-label") && divider.tabIndex === 0 && second.dataset.gpuiId !== id &&
                divider.dataset.gpuiAction === "resize" && divider.getAttribute("aria-controls") === app.aside.id &&
                JSON.parse(divider.dataset.gpuiActions).includes(divider.dataset.gpuiAction) &&
                !fixed.root.querySelector('[role="separator"]') &&
                ["setRatio","inspect","reset"].every(key => !(key in fixed)) &&
                Math.abs(fixed.aside.getBoundingClientRect().width / fixed.root.clientWidth - .44) < .002 &&
                other.inspect(id) === null && app.inspect(second.dataset.gpuiId) === null;
        }"""), "Static layout changed or divider identities overlap"
        ratio(44)
        assert fixture.evaluate("""({app,divider}) =>
            [NaN, Infinity, "45", null].every(value => app.setRatio(value) === false) &&
            app.inspect(divider.dataset.gpuiId).ratio === 44""")
        for requested, actual in [(22, 30), (70, 60), (43.7, 44)]:
            assert fixture.evaluate("({app}, value) => app.setRatio(value)", requested)
            ratio(actual)
        divider.focus()
        for key, value in [("ArrowRight", 45), ("ArrowLeft", 44), ("Home", 30),
                           ("ArrowLeft", 30), ("End", 60), ("ArrowRight", 60)]:
            page.keyboard.press(key)
            expect(divider).to_be_focused()
            ratio(value)
        assert fixture.evaluate("""({app,divider}) => {
            app.setRatio(38);
            return app.inspect(divider.dataset.gpuiId)?.ratio === 38 &&
                JSON.parse(divider.dataset.gpuiState).valuenow === "38";
        }"""), "setRatio did not publish synchronously"
        ratio(38)
        divider.dblclick()
        ratio(44)

        # Drag by 10% of the content width, well outside the separator hit target.
        divider.scroll_into_view_if_needed()
        box = divider.bounding_box()
        x, y = box["x"] + box["width"] / 2, box["y"] + box["height"] / 2
        page.mouse.move(x, y)
        page.mouse.down()
        try:
            page.mouse.move(x + 100, y, steps=5)
        finally:
            page.mouse.up()
        ratio(54)
        fixture.evaluate("({app}) => app.reset()")
        ratio(44)

        # A keyboard change supersedes a pending pointer release.
        page.mouse.move(x, y)
        page.mouse.down()
        page.keyboard.press("End")
        page.mouse.up()
        ratio(60)
        fixture.evaluate("({app}) => app.reset()")
        host.evaluate("el => { el.style.transformOrigin='top left'; el.style.transform='scale(.5)'; }")
        divider.scroll_into_view_if_needed()
        box = divider.bounding_box()
        x, y = box["x"] + box["width"] / 2, box["y"] + box["height"] / 2
        page.mouse.move(x, y)
        page.mouse.down()
        page.mouse.move(x + 50, y)
        page.mouse.up()
        ratio(54)
        host.evaluate("el => el.style.transform=''")
        fixture.evaluate("({app}) => app.reset()")
        host.evaluate("el => { el.dir = 'rtl'; el.dataset.mode = 'dark'; }")
        divider.press("ArrowLeft")
        ratio(45)
        divider.press("ArrowRight")
        ratio(44)
        divider.press("Shift+ArrowRight")
        ratio(39)
        fixture.evaluate("({app}) => app.setRatio(51)")
        ratio(51)
        host.evaluate("el => el.style.width = '40rem'")
        expect(split.locator('[role="separator"]')).to_be_hidden()
        expect(split).to_be_focused()
        assert fixture.evaluate("""({app, divider}) =>
            app.inspect(divider.dataset.gpuiId) === null && !app.reset() && !app.setRatio(32) && app.setRatio(30) === false &&
            app.main.getBoundingClientRect().top >= app.aside.getBoundingClientRect().bottom - 1
        """), "Stacked layout still exposes a divider"
        host.evaluate("el => el.style.width = '44rem'")
        ratio(51)

        expect(split).to_be_focused()
        # A later resize must not reclaim focus from another instance.
        other_root = host.locator('[data-gpui-scope="split-layout"]').last
        other_root.get_by_role("separator").focus()
        host.evaluate("el => el.style.width = '40rem'")
        expect(other_root).to_be_focused()
        host.evaluate("el => el.style.width = '44rem'")
        ratio(51)
        divider.focus()
        host.evaluate("""el => {
            const button = el.appendChild(document.createElement("button"));
            el.style.width = "40rem";
            button.focus();
        }""")
        expect(split.locator('[role="separator"]')).to_be_hidden()
        host.evaluate("el => new Promise(done => requestAnimationFrame(() => requestAnimationFrame(() => done())))")
        expect(host.get_by_role("button")).to_be_focused()
        host.evaluate("el => el.style.width = '44rem'")
        ratio(51)
        assert fixture.evaluate("""({app, divider, other}) => {
            const id = divider.dataset.gpuiId;
            const clone = divider.cloneNode(true);
            divider.replaceWith(clone);
            const missing = app.inspect(id) === null;
            clone.replaceWith(divider);
            const before = divider.getAttribute("aria-valuenow");
            app.destroy();
            divider.dispatchEvent(new KeyboardEvent("keydown", {key:"Home", bubbles:true}));
            divider.dispatchEvent(new MouseEvent("dblclick", {bubbles:true}));
            return missing && !divider.isConnected && app.inspect(id) === null &&
                app.setRatio(33) === false && app.reset() === false &&
                divider.getAttribute("aria-valuenow") === before &&
                other.root.querySelector('[role="separator"]').getAttribute("aria-valuenow") === "44";
        }"""), "Stale divider accepted or another mount affected"
    finally:
        fixture.evaluate("""({host,app,fixed,other}) => {
            app.destroy(); fixed.destroy(); other.destroy(); host.remove();
        }""")
        fixture.dispose()
        if viewport:
            page.set_viewport_size(viewport)
