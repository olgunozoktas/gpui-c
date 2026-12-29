"""Exercise scene 108 in two live previews and on the generated docs page."""
import shutil
import threading
from functools import partial
from http.server import ThreadingHTTPServer

from playwright.sync_api import expect, sync_playwright

from test_tab_keys import Handler, SITE


def check(browser, url, width, scalar):
    page = browser.new_page(viewport={"width": width, "height": 850}, has_touch=width < 768)
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.goto(url + "wasm/manifest.json")
    page.set_content("""
        <button id="before">Before</button>
        <canvas id="first" tabindex="0"></canvas><div id="mirror"></div>
        <button id="between">Between</button>
        <canvas id="second"></canvas><div id="other"></div>
        <button id="after">After</button>
    """)
    variant = page.evaluate("""async forceScalar => {
        const {loadGpuiWasmModule} = await import("./gpui-c.js");
        const runtime = await loadGpuiWasmModule({forceScalar});
        const opts = {sceneId:108, width:Math.min(innerWidth - 20, 640), height:320};
        window.mountDefault = () => runtime.mountCanvas(first, opts);
        window.mountShadow = root => runtime.mountCanvas(first, {...opts,a11yRoot:root});
        window.mountFirst = () => runtime.mountCanvas(first, {...opts, a11yRoot:mirror});
        window.apps = [mountFirst(), runtime.mountCanvas(second, {...opts, a11yRoot:other})];
        document.addEventListener("keydown", ev => { window.lastKey = ev; }, true);
        document.addEventListener("cancel", ev => { window.lastCancel = ev; }, true);
        return runtime.meta.variant;
    }""", scalar)
    assert variant == ("scalar" if scalar else "simd128"), variant

    def verify(instance=None, focused=None):
        """Only an instance with a focused Cancel or Archive should be open."""
        page.evaluate("""([instance, focused]) => {
            const labels = {"1030":"Archive project", "1031":"Archive project?",
                            "1032":"Cancel", "1033":"Archive"};
            [mirror, other].forEach((root, n) => {
                const api = apps[n], open = instance === n && focused !== "1030";
                api.stepNow(performance.now());
                if (api.getProp("open") !== open || root.querySelectorAll("button").length !== (open ? 2 : 1))
                    throw Error("Unexpected open state in instance " + n);
                for (const [id, label] of Object.entries(labels)) {
                    const nodes = root.querySelectorAll('[data-gpui-id="' + id + '"]');
                    const info = api.inspect(id);
                    if (open === (id === "1030")) {
                        if (info || nodes.length) throw Error("Stale control " + id);
                        continue;
                    }
                    const el = nodes[0], active = instance === n && focused === id;
                    const dialog = id === "1031";
                    if (nodes.length !== 1 || info.role !== (dialog ? "dialog" : "button") ||
                        info.label !== label || info.state.disabled || info.state.focused !== active ||
                        (document.activeElement === el) !== active ||
                        !(info.bounds.w > 0 && info.bounds.h > 0) ||
                        JSON.stringify(info.state) !== el.dataset.gpuiState ||
                        JSON.stringify(info.actions) !== el.dataset.gpuiActions)
                        throw Error("Snapshot mismatch " + n + " " + id + " " + JSON.stringify(info));
                    if (dialog) {
                        const desc = document.getElementById(el.getAttribute("aria-describedby"));
                        if (!el.matches('dialog:modal[aria-modal="true"]') || !desc || !el.contains(desc) ||
                            desc.textContent.trim() !== "You can restore it later." || info.actions.length)
                            throw Error("Invalid modal semantics");
                    } else if (el.type !== "button" || el.disabled || el.tabIndex !== 0 ||
                               (open ? info.parentId !== "1031" || el.dataset.gpuiParentId !== "1031"
                                     : el.getAttribute("aria-haspopup") !== "dialog") ||
                               el.textContent.trim() !== label || !!el.closest("dialog") !== open ||
                               info.actions.slice().sort().join() !== "activate,focus")
                        throw Error("Invalid button " + id);
                }
            });
        }""", [instance, focused])
        if focused in ("1032", "1033"):
            root = page.locator(("#mirror", "#other")[instance])
            modal = root.get_by_role("dialog", name="Archive project?", exact=True)
            expect(modal).to_be_visible()
            expect(modal).to_have_accessible_description("You can restore it later.")

    verify()
    page.focus("#before")
    for n, start, end in ((0, "Enter", "#between"), (1, "Space", "#after")):
        page.keyboard.press("Tab")
        verify(n, "1030")
        page.keyboard.press(start)
        verify(n, "1032")
        assert page.evaluate("""n => {
            const api = apps[n], covered = apps[1-n];
            return !api.activate("1030") && !api.focus("1030") && !api.activate("1031") &&
                   !covered.focus("1030") && !covered.activate("1030");
        }""", n)
        for key in ("Tab", "Shift+Tab"):
            for target in ("1033", "1032"):
                page.keyboard.press(key)
                verify(n, target)
                assert page.evaluate("lastKey.defaultPrevented"), key
        page.evaluate("window.lastCancel = null")
        page.keyboard.press("Escape")
        verify(n, "1030")
        assert page.evaluate("lastCancel?.defaultPrevented")
        page.keyboard.press("Tab")
        expect(page.locator(end)).to_be_focused()
        verify()

    page.evaluate("apps[0].setPropI32(1, 0)")
    for target in ("1032", "1033"):
        assert page.evaluate('apps[0].activate("1030")')
        verify(0, "1032")
        if target == "1033":
            page.keyboard.press("Tab")
        page.keyboard.press("Enter")
        verify(0, "1030")
        assert page.evaluate('!apps[0].activate("1033") && !apps[0].focus("1032")')

    for change in ("reset", "scene", "destroy"):
        assert page.evaluate('apps[0].activate("1030")')
        verify(0, "1032")
        page.evaluate("""change => {
            const api = apps[0];
            window.oldModal = mirror.querySelector("dialog");
            window.oldArchive = oldModal.querySelector('[data-gpui-id="1033"]');
            if (change === "destroy") {
                api.destroy();
                if (mirror.childElementCount || first.tabIndex !== 0) throw Error("Incomplete teardown");
                apps[0] = mountFirst();
            } else {
                if (change === "scene") api.selectScene(101);
                else api.triggerAction(1);
                api.stepNow(performance.now());
                if (change === "scene") api.selectScene(108);
            }
            if (oldModal.isConnected || oldArchive.isConnected || document.querySelector(":modal"))
                throw Error("Leaked modal after " + change);
        }""", change)
        if change == "reset":
            verify(0, "1030")
        else:
            verify()
        page.focus("#before")
        expect(page.locator("#before")).to_be_focused()
        page.keyboard.press("Tab")
        page.keyboard.press("Enter")
        verify(0, "1032")
        page.evaluate("""() => {
            const modal = mirror.querySelector("dialog");
            modal.append(oldArchive);
            oldArchive.click();
            oldArchive.remove();
            oldModal.dispatchEvent(new Event("cancel", {cancelable:true}));
        }""")
        verify(0, "1032")
        page.keyboard.press("Escape")
        verify(0, "1030")

    # The host can redirect native autofocus while showModal is still running.
    page.evaluate("""() => {
        before.focus();
        let redirected = false;
        function redirect({target}) {
            if (target.dataset.gpuiId !== "1032") return;
            mirror.removeEventListener("focus", redirect, true);
            const archive = mirror.querySelector('[data-gpui-id="1033"]');
            archive.focus();
            redirected = document.activeElement === archive;
        }
        mirror.addEventListener("focus", redirect, true);
        if (!apps[0].activate("1030")) throw Error("Cannot open dialog");
        apps[0].stepNow(performance.now());
        if (!redirected || document.activeElement.dataset.gpuiId !== "1033")
            throw Error("Lost host focus redirect during dialog open");
    }""")
    verify(0, "1033")
    page.keyboard.press("Escape")
    verify(0, "1030")

    # Native showModal and close can synchronously transfer focus, as can
    # the explicit restoration of the newly rendered opener.
    for target in ("1032", "before", "1030"):
        for change in ("scene", "destroy"):
            page.evaluate("""([target, change]) => {
                const api = apps[0];
                const step = () => api.stepNow(performance.now());
                before.focus();
                if (target !== "1032") {
                    if (!api.activate("1030")) throw Error("Cannot open dialog");
                    step();
                }
                let replaced = false;
                function replace(ev) {
                    if ((ev.target.dataset.gpuiId || ev.target.id) !== target) return;
                    document.removeEventListener("focus", replace, true);
                    replaced = true;
                    if (change === "destroy") api.destroy();
                    else {
                        api.selectScene(101);
                        step();
                    }
                }
                document.addEventListener("focus", replace, true);
                if (!api.activate(target === "1032" ? "1030" : "1032"))
                    throw Error("Cannot trigger focus transfer");
                step();
                if (!replaced || document.querySelector("dialog") || !apps[1].focus("1030"))
                    throw Error("Modal ownership after " + change + " during focus on " + target);
                if (change === "destroy") {
                    if (mirror.childElementCount || first.tabIndex !== 0)
                        throw Error("Stale controls after teardown");
                    apps[0] = mountFirst();
                } else {
                    const ids = Array.from(mirror.children, el => el.dataset.gpuiId);
                    if (first.dataset.gpuiComponent !== "checkbox" ||
                        ids.join() !== "1002,1003,1004" || ids.some(id => !api.inspect(id)))
                        throw Error("Replacement scene overwritten");
                    api.selectScene(108);
                    step();
                }
                before.focus();
            }""", [target, change])
            verify()

    page.evaluate("apps.forEach(api => api.destroy())")
    assert page.evaluate("""first.tabIndex === 0 && !second.hasAttribute("tabindex") &&
        !mirror.childElementCount && !other.childElementCount && !document.querySelector(":modal")""")
    page.evaluate("""() => {
        const api = window.fallback = mountDefault();
        const step = id => {
            api.stepNow(performance.now());
            if (document.activeElement.dataset.gpuiId !== id || !api.inspect(id)?.state.focused)
                throw Error("Default mount focus mismatch for " + id);
        };
        api.setPropI32(11, 1);
        api.setPropI32(11, 0);
        step("1030");
        api.activate("1030");
        step("1032");
        api.focus("1033");
        step("1033");
        api.setPropI32(11, 0);
        api.setPropI32(11, 1);
        step("1032");
    }""")
    expect(page.locator("dialog:modal")).to_be_visible()
    page.mouse.click(2, 2)
    expect(page.locator("dialog button").first).to_be_focused()
    page.keyboard.press("Tab")
    expect(page.locator("dialog button").last).to_be_focused()
    page.evaluate("""() => {
        fallback.stepNow(performance.now());
        if (!fallback.inspect("1033").state.focused) throw Error("Lost fallback focus");
        fallback.destroy();
        if (document.querySelector("dialog")) throw Error("Leaked fallback dialog");
    }""")
    page.evaluate("""() => {
        const shadow = mirror.attachShadow({mode:"open"});
        const root = shadow.appendChild(document.createElement("div"));
        const api = mountShadow(root);
        let redundant = 0;
        root.addEventListener("focus", ev => {
            if (ev.target.dataset.gpuiId === "1032") {
                const native = ev.target.focus.bind(ev.target);
                ev.target.focus = opts => { redundant++; native(opts); };
            }
        },true);
        for (const [action,expected] of [["1030","1032"],["1032","1030"]]) {
            if (!api.activate(action)) throw Error("Rejected shadow action");
            api.stepNow(performance.now());
            if (shadow.activeElement?.dataset.gpuiId !== expected ||
                !api.inspect(expected).state.focused || redundant)
                throw Error("Incorrect shadow focus transfer");
        }
        api.destroy();
    }""")
    assert not errors, errors

    page.goto(url + "components/dialog/?variant=" + ("scalar" if scalar else "auto"))
    layer = page.locator(".dialog-layer")
    opener = layer.get_by_role("button", name="Archive project", exact=True)
    dialog = layer.get_by_role("dialog", name="Archive project?", exact=True)

    page.evaluate("""() => {
        window.aligned = el => {
            const api = window.__gpuiDocs.instance;
            const canvas = api.canvas.getBoundingClientRect();
            const target = el.getBoundingClientRect();
            const {x,y,w,h} = api.inspect(el.dataset.gpuiId).bounds;
            const sx = canvas.width/api.canvas.width, sy = canvas.height/api.canvas.height;
            return Math.abs(target.left - canvas.left - x*sx) < 1 &&
                   Math.abs(target.top - canvas.top - y*sy) < 1 &&
                   Math.abs(target.width - w*sx) < 1 && Math.abs(target.height - h*sy) < 1;
        };
        // A later frame can repair geometry after a host focus handler saw it.
        document.addEventListener("focus", ({target}) => {
            const id = target.dataset.gpuiId;
            if (id === "1032" || id === "1030")
                window.firstFocus[id] ??= aligned(target);
        }, true);
        window.firstFocus = {};
    }""")

    def click_and_check_focus(button, destination, expected_id):
        button.scroll_into_view_if_needed()
        expect(button).to_be_in_viewport()
        assert button.evaluate("el => aligned(el)"), button.bounding_box()
        page.evaluate("window.firstFocus = {}")
        button.click()
        expect(destination).to_be_focused()
        assert page.evaluate("id => firstFocus[id]", expected_id), (expected_id, page.viewport_size)

    expect(page.locator(".inspector")).not_to_have_attribute("open", "")
    for w, action in ((390 if width == 1360 else 1360, "Cancel"), (width, "Archive")):
        opener.evaluate("el => el.scrollIntoView({block:'center',behavior:'instant'})")
        click_and_check_focus(opener, dialog.get_by_role("button", name="Cancel"), "1032")
        assert dialog.evaluate("el => el.scrollTop === 0 && el.scrollLeft === 0")
        expect(page.locator("#ctrl-open")).to_be_checked()
        page.set_viewport_size({"width": w, "height": 850})
        page.wait_for_function("""() => {
            const canvas = window.__gpuiDocs.instance.canvas;
            return canvas.width === Math.max(280, Math.min(760, canvas.parentElement.clientWidth));
        }""")
        expect(dialog.get_by_role("button", name="Cancel")).to_be_focused()
        target = dialog.get_by_role("button", name=action, exact=True)
        click_and_check_focus(target, opener, "1030")
        expect(page.locator("#ctrl-open")).not_to_be_checked()
    expect(page.locator(".inspector")).not_to_have_attribute("open", "")
    assert not errors, errors
    page.close()
    print(width, variant, "dialog navigation passed")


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
