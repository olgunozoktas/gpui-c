"""Check scene 107 against the painted C snapshot on two live canvases."""
import shutil
import threading
from functools import partial
from http.server import ThreadingHTTPServer

from playwright.sync_api import expect, sync_playwright

from test_tab_keys import Handler, SITE

DEFAULT = (True, False)
UNDO_ONLY = (False, True)
BOTH = (True, True)
CLOSED = (False, False)


def check_hover(page, header):
    canvas = page.locator("#gpui-demo-canvas")
    canvas.evaluate("el => el.scrollIntoView({block:'center', behavior:'instant'})")
    probe = header.evaluate_handle("""async button => {
        await new Promise(requestAnimationFrame);
        const api = window.__gpuiDocs.instance;
        const original = api.onFrame, pixels = api.canvas.toDataURL();
        const background = () => getComputedStyle(button).backgroundColor;
        const idle = background();
        let paints = 0;
        api.onFrame = frame => {
            if (frame.rendered) paints++;
            original?.call(api, frame);
        };
        return {
            async sample() {
                await new Promise(requestAnimationFrame);
                return [background() !== idle, api.canvas.toDataURL() === pixels, paints];
            },
            restore() { api.onFrame = original; }
        };
    }""")
    header.hover()
    assert probe.evaluate("p => p.sample()") == [True, True, 0]
    # Move off the overlaid button onto the canvas, then across its background.
    for x in (30, 60, 90):
        canvas.hover(position={"x": x, "y": 235})
        sample = probe.evaluate("p => p.sample()")
        assert sample == [False, True, 0], sample
    probe.evaluate("p => p.restore()")
    probe.dispose()

    # Move the second button out from under a stationary mouse and back.
    # A canvas leave must not dirty an already unhovered C scene.
    page.locator(".accordion-layer button").last.hover()
    page.evaluate("""async () => {
        const a = window.__gpuiDocs.instance;
        const frame = () => new Promise(requestAnimationFrame);
        await frame();
        const original = a.onFrame;
        let paints = 0;
        a.onFrame = t => {
            if (t.rendered) paints++;
            original.call(a,t);
        };
        try {
            for (const expanded of [false,true]) {
                if (!a.setExpanded("1020",expanded) || a.stepNow(performance.now()) !== 1)
                    throw Error("Expected one header change");
                await frame();
                await frame();
            }
            if (paints !== 2) throw Error("Unexpected stationary pointer paints: " + paints);
        } finally {
            a.onFrame = original;
        }
    }""")


def check(browser, url, width, scalar):
    page = browser.new_page(viewport={"width": width, "height": 850}, has_touch=width < 768)
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.goto(url + "wasm/manifest.json")
    page.set_content("""
        <button id="before">Before</button>
        <canvas id="first" tabindex="0"></canvas><div id="mirror"></div>
        <button id="between">Between</button>
        <canvas id="second"></canvas>
        <button id="after">After</button>
    """)
    variant = page.evaluate("""async forceScalar => {
        const {loadGpuiWasmModule} = await import("./gpui-c.js");
        const runtime = await loadGpuiWasmModule({forceScalar});
        const opts = {sceneId:107, width:Math.min(innerWidth - 20, 640), height:290};
        window.mountFirst = () => runtime.mountCanvas(first, {...opts, a11yRoot:mirror});
        window.apps = [mountFirst(), runtime.mountCanvas(second, opts)];
        return runtime.meta.variant;
    }""", scalar)
    assert variant == ("scalar" if scalar else "simd128"), variant

    def verify(a, b, focus=None):
        """Focus is the (instance, header) pair, or neither instance."""
        # Chromium omits canvas fallback descendants from Playwright role queries.
        page.evaluate("""([a, b, focus]) => {
            const sections = [
                ["1020", "expanded", "How do I invite people?", "Open Team and select Invite."],
                ["1021", "undo_expanded", "Can I undo an edit?", "Use Undo in the Edit menu."]
            ];
            [mirror, second].forEach((root, n) => {
                const api = apps[n];
                api.stepNow(performance.now());
                const buttons = root.querySelectorAll("button");
                if (buttons.length !== 2 || root.querySelectorAll('[role=region]').length !== 2)
                    throw Error("Wrong section count in instance " + n);
                buttons.forEach((el, i) => {
                    const [id, prop, label, answer] = sections[i];
                    const open = [a,b][n][i], focused = focus?.[0] === n && focus[1] === i;
                    const info = api.inspect(id);
                    const heading = el.parentElement;
                    if (!heading.matches("h1,h2,h3,h4,h5,h6,[role=heading][aria-level]") ||
                        heading.children.length !== 1 || el.type !== "button" || el.tabIndex !== 0 ||
                        el.disabled || el.dataset.gpuiId !== id || el.textContent !== label ||
                        info.role !== "button" || info.label !== label || info.state.disabled ||
                        info.state.focused !== focused || (document.activeElement === el) !== focused ||
                        info.state.expanded !== open || el.getAttribute("aria-expanded") !== String(open) ||
                        api.getProp(prop) !== open || JSON.stringify(info.state) !== el.dataset.gpuiState ||
                        JSON.stringify(info.actions) !== el.dataset.gpuiActions ||
                        info.actions.slice().sort().join() !== "activate,focus,setExpanded")
                        throw Error("Header mismatch " + n + " " + id + " " + JSON.stringify(info));
                    const region = document.getElementById(el.getAttribute("aria-controls"));
                    if (!region || !root.contains(region) || region.getAttribute("role") !== "region" ||
                        document.getElementById(region.getAttribute("aria-labelledby")) !== el ||
                        region.hidden === open || region.textContent.trim() !== answer)
                        throw Error("Region mismatch " + n + " " + id);
                });
            });
        }""", [a, b, focus])

    verify(DEFAULT, DEFAULT)
    assert page.evaluate("""() => {
        const {ex, handle} = apps[0];
        return ex.gpui_web_set_expanded(handle, 1020n, 2) < 0 &&
               ex.gpui_web_set_expanded(handle, 1030n, 1) < 0 &&
               ex.gpui_web_accordion_answer_ptr(2) === 0;
    }""")
    page.focus("#before")
    page.keyboard.press("Tab")
    verify(DEFAULT, DEFAULT, (0, 0))
    page.keyboard.press("Enter")
    verify(CLOSED, DEFAULT, (0, 0))
    page.keyboard.press("Tab")
    verify(CLOSED, DEFAULT, (0, 1))
    page.keyboard.press("Space")
    verify(UNDO_ONLY, DEFAULT, (0, 1))
    page.keyboard.press("Shift+Tab")
    page.keyboard.press("Space")
    verify(BOTH, DEFAULT, (0, 0))
    for label in ("How do I invite people?", "Can I undo an edit?"):
        root = page.locator("#mirror")
        heading = root.get_by_role("heading", name=label, exact=True)
        expect(heading.get_by_role("button", name=label, expanded=True)).to_have_count(1)
        expect(root.get_by_role("region", name=label, exact=True)).to_be_visible()
    page.evaluate("apps[0].selectScene(107)")
    verify(BOTH, DEFAULT, (0, 0))
    page.keyboard.press("Tab")
    page.keyboard.press("Tab")
    expect(page.locator("#between")).to_be_focused()
    verify(BOTH, DEFAULT)
    page.keyboard.press("Tab")
    verify(BOTH, DEFAULT, (1, 0))
    page.keyboard.press("Enter")
    page.keyboard.press("Tab")
    page.keyboard.press("Space")
    verify(BOTH, UNDO_ONLY, (1, 1))
    page.keyboard.press("Tab")
    expect(page.locator("#after")).to_be_focused()
    verify(BOTH, UNDO_ONLY)

    def click_header(header_id):
        point = page.evaluate("""id => {
            const {x,y,w,h} = apps[0].inspect(id).bounds;
            return {x:x+w/2, y:y+h/2};
        }""", header_id)
        page.locator("#first").click(position=point)

    page.evaluate("""() => {
        mirror.inert = true;
        if (apps[0].activate("1020") || apps[0].setExpanded("1020", false)) throw Error("Inert action");
        mirror.inert = false;
        mirror.hidden = true;
        if (apps[0].focus("1020")) throw Error("Hidden focus");
        mirror.hidden = false;
        // A hover paint may restore the C flags between mousemove and
        // pointerdown. Apply the test override at the actual dispatch.
        window.disabledProbe = false;
        first.addEventListener("pointerdown", () => {
            mirror.querySelector("button").disabled = true;
            window.disabledProbe = true;
        }, {capture:true, once:true});
    }""")
    click_header("1020")
    assert page.evaluate("window.disabledProbe")
    page.evaluate('mirror.querySelector("button").disabled = false')
    verify(BOTH, UNDO_ONLY)
    page.evaluate("""() => {
        const rect = first.getBoundingClientRect();
        first.dispatchEvent(new PointerEvent("pointerdown", {clientX:rect.left+15, clientY:rect.top+25}));
        first.dispatchEvent(new PointerEvent("pointerup", {bubbles:true}));
        const header = mirror.querySelector("button");
        header.focus();
        header.click();
    }""")
    verify(UNDO_ONLY, UNDO_ONLY, (0, 0))
    click_header("1021")  # This header moved after the first one closed.
    verify(CLOSED, UNDO_ONLY, (0, 1))
    page.locator("#first").click(position={"x": 20, "y": 270})
    verify(CLOSED, UNDO_ONLY)
    page.evaluate("""() => {
        const api = apps[0];
        api.setPropI32(1, 0);
        api.setPropI32(22, 1);
        if (!api.focus("1020")) throw Error("Focus rejected");
    }""")
    verify(UNDO_ONLY, UNDO_ONLY, (0, 0))
    page.evaluate("apps[0].triggerAction(1)")
    verify(DEFAULT, UNDO_ONLY, (0, 0))
    assert page.evaluate('apps[0].setExpanded("1021", true)')
    verify(BOTH, UNDO_ONLY, (0, 1))
    assert page.evaluate('apps[0].activate("1021")')
    verify(DEFAULT, UNDO_ONLY, (0, 1))

    page.evaluate("""() => {
        const api = apps[0];
        let paints = 0;
        api.onFrame = ({rendered}) => { if (rendered) paints++; };
        if (!api.setExpanded("1020", false) || !api.setExpanded("1020", false) ||
            !api.setExpanded("1021", true) || !api.activate("1020") || !api.activate("1020") ||
            !api.setExpanded("1021", true)) throw Error("Rapid action rejected");
        if (paints) throw Error("Intermediate presentation");
        api.stepNow(performance.now());
        if (paints !== 1) throw Error("Expected one batched presentation");
        if (!api.setExpanded("1021", true) || api.setExpanded("1021", 1) ||
            api.setExpanded("9999", true) || api.activate("9999") || api.select("1020"))
            throw Error("Unexpected action result");
        api.stepNow(performance.now());
        if (paints !== 1) throw Error("Redundant presentation");
        api.onFrame = null;
    }""")
    verify(UNDO_ONLY, UNDO_ONLY, (0, 0))

    for change in ("scene", "destroy"):
        page.evaluate("""change => {
            const api = apps[0], old = mirror.querySelector("button");
            const region = document.getElementById(old.getAttribute("aria-controls"));
            if (change === "scene") {
                api.selectScene(101);
                api.stepNow(performance.now());
                if (api.inspect("1003").state.checked) throw Error("Accordion changed checkbox");
            } else {
                api.destroy();
            }
            if (first.tabIndex !== 0 || old.isConnected || region.isConnected || api.inspect("1020") ||
                api.focus("1020") || api.activate("1020") || api.setExpanded("1020", true))
                throw Error("Stale accordion after " + change);
            if (change === "scene") {
                api.selectScene(107);
                api.stepNow(performance.now());
            } else {
                apps[0] = mountFirst();
            }
            // Reinsert a stale target beside its replacement with the same local ID.
            mirror.querySelector("button").after(old);
            old.focus();
            apps[0].stepNow(performance.now());
            if (apps[0].inspect("1020").state.focused) throw Error("Accepted stale focus");
            old.click();
            old.remove();
        }""", change)
        verify(UNDO_ONLY if change == "scene" else DEFAULT, UNDO_ONLY)
        page.focus("#before")
        page.keyboard.press("Tab")
        verify(UNDO_ONLY if change == "scene" else DEFAULT, UNDO_ONLY, (0, 0))
    page.evaluate("apps.forEach(api => api.destroy())")
    assert page.evaluate("""first.tabIndex === 0 && !second.hasAttribute("tabindex") &&
        !mirror.childElementCount && !second.childElementCount""")
    assert not errors, errors
    page.goto(url + "components/accordion/?variant=" + ("scalar" if scalar else "auto"))
    layer = page.locator(".accordion-layer")
    expect(layer.get_by_role("button").nth(0)).to_have_attribute("aria-expanded", "true")
    check_hover(page, layer.get_by_role("button").first)
    page.evaluate("""() => {
        const menu = document.getElementById("menu-toggle");
        const sidebar = document.getElementById("sidebar");
        const observer = new MutationObserver(()=>{});
        const [one,two] = document.querySelectorAll(".accordion-layer button");
        menu.click();
        const compact = matchMedia("(max-width:900px)").matches;
        if (sidebar.classList.contains("open") !== compact ||
            menu.getAttribute("aria-expanded") !== String(compact))
            throw Error("Menu state disagrees with breakpoint");
        one.focus();
        if (sidebar.classList.contains("open") || menu.getAttribute("aria-expanded") !== "false")
            throw Error("Menu did not close on focus exit");
        observer.observe(menu,{attributes:true,attributeFilter:["aria-expanded"]});
        two.focus();
        one.focus();
        if (observer.takeRecords().length) throw Error("Redundant menu updates");
        observer.disconnect();
    }""")
    # Check both controls before an observer or another frame can catch up.
    page.evaluate("""pairs => {
        const api = window.__gpuiDocs.instance;
        const controls = ["ctrl-expanded", "ctrl-undo_expanded"].map(id => document.getElementById(id));
        for (const pair of pairs) {
            controls.forEach((el, i) => api.setPropI32(Number(el.dataset.propId), Number(pair[i])));
            api.stepNow(performance.now());
            controls.forEach((el, i) => {
                if (el.checked !== pair[i] || JSON.parse(el.dataset.gpuiState).checked !== pair[i])
                    throw Error("Stale accordion checkbox " + el.id);
            });
        }
    }""", [UNDO_ONLY, DEFAULT])
    for w in (width, 390 if width == 1360 else 1360):
        page.set_viewport_size({"width": w, "height": 850})
        page.wait_for_function("""() => {
            const canvas = window.__gpuiDocs.instance.canvas;
            return canvas.width === Math.max(280, Math.min(760, canvas.parentElement.clientWidth));
        }""")
        first = layer.get_by_role("button").nth(0)
        second = layer.get_by_role("button").nth(1)
        old = second.bounding_box()
        first.click()
        expect(first).to_have_attribute("aria-expanded", "false")
        assert abs(old["y"] - second.bounding_box()["y"] - 36) < 1
        # The direct canvas host uses C hover even when docs supply overlays.
        # Cross the moved headers and their half-open right edge in one task.
        page.evaluate("""() => {
            const a = window.__gpuiDocs.instance;
            const move = (x,y,expected) => {
                if (a.ex.gpui_web_pointer(a.handle,x,y,0,0) !== 0 ||
                    a.stepNow(performance.now()) !== expected) throw Error("Unexpected hover paint");
            };
            const one = a.inspect("1020").bounds, two = a.inspect("1021").bounds;
            move(one.x,one.y,1);
            move(two.x,two.y,1);
            move(two.x+two.w-1,two.y+1,0);
            move(two.x+two.w,two.y+1,1);
            move(-1,-1,0);
        }""")
        second.click()
        expect(page.locator("#ctrl-undo_expanded")).to_be_checked()
        page.locator("#btn-reset-demo").click()
        expect(first).to_have_attribute("aria-expanded", "true")
        expect(second).to_have_attribute("aria-expanded", "false")
    assert not errors, errors
    page.close()
    print(width, variant, "accordion navigation passed")


if __name__ == "__main__":
    handler = partial(Handler, directory=str(SITE))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = p.chromium.launch(executable_path=shutil.which("chromium"))
        for width in (1360, 390):
            for scalar in (False, True):
                check(browser, f"http://127.0.0.1:{server.server_port}/", width, scalar)
        browser.close()
        server.shutdown()
