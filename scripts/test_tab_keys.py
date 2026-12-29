"""Exercise horizontal tabs on two live canvases in the generated site."""
import shutil
import threading
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import expect, sync_playwright

SITE = Path(__file__).resolve().parents[1] / "_site"


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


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
        const opts = {sceneId:106, width:Math.min(innerWidth - 20, 640), height:270};
        window.mountFirst = () => runtime.mountCanvas(first, {...opts, a11yRoot:mirror});
        window.apps = [mountFirst(), runtime.mountCanvas(second, opts)];
        window.tabs = root => [...root.querySelectorAll('[role=tab]')];
        window.ids = [mirror, second].map(root => tabs(root).map(el => el.dataset.gpuiId));
        window.key = (el, key, options) => el.dispatchEvent(
            new KeyboardEvent("keydown", {key, bubbles:true, cancelable:true, ...options}));
        document.addEventListener("keydown", ev => { window.consumed = ev.defaultPrevented; });
        return runtime.meta.variant;
    }""", scalar)
    assert variant == ("scalar" if scalar else "simd128"), variant
    group = page.locator("#mirror").get_by_role("tablist", name="Workspace views", exact=True)
    expect(group).to_have_count(1)
    for name in ("Work", "Files", "Team", "Log"):
        expect(group.get_by_role("tab", name=name, exact=True)).to_have_count(1)

    def verify(a, b, focus=None, focused_tab=None):
        """Check selected indexes and the optional focused instance and tab."""
        # Chromium omits canvas fallback descendants from Playwright role queries.
        page.evaluate("""([a, b, focus, focusedTab]) => {
            const content = [["Work", "My tasks", "Review typography", "Update color tokens"],
                             ["Files", "Recent files", "Styles.json", "Cover.png"],
                             ["Team", "Members", "Alex Chen", "Sam Rivera"],
                             ["Log", "Activity", "Project created", "Invite accepted"]];
            [mirror, second].forEach((root, n) => {
                const api = apps[n], selected = [a,b][n];
                api.stepNow(performance.now());
                const lists = root.querySelectorAll('[role=tablist]');
                if (lists.length !== 1 || lists[0].getAttribute("aria-label") !== "Workspace views" ||
                    tabs(lists[0]).length !== 4 || root.querySelectorAll('[role=tabpanel]').length !== 4 ||
                    api.getProp("tab") !== selected) throw Error("Invalid group or selection " + n);
                tabs(lists[0]).forEach((el,i) => {
                    const id = ids[n][i], active = selected === i;
                    const focused = focus === n && i === (focusedTab ?? selected);
                    const info = api.inspect(id);
                    const panel = document.getElementById(el.getAttribute("aria-controls"));
                    const [name, ...lines] = content[i];
                    if (el.dataset.gpuiId !== id || el.getAttribute("aria-label") !== name ||
                        info.label !== name || info.role !== "tab" || info.state.selected !== active ||
                        info.state.focused !== focused || (document.activeElement === el) !== focused ||
                        JSON.stringify(info.state) !== el.dataset.gpuiState ||
                        el.tabIndex !== (active ? 0 : -1) || el.getAttribute("aria-selected") !== String(active))
                        throw Error("DOM/C tab mismatch " + n + " " + name + " " + JSON.stringify(info.state));
                    if (!panel || !root.contains(panel) || panel.getAttribute("role") !== "tabpanel" ||
                        document.getElementById(panel.getAttribute("aria-labelledby")) !== el ||
                        panel.hidden === active || lines.some(line => !panel.textContent.includes(line)))
                        throw Error("Panel mismatch " + n + " " + name);
                });
            });
        }""", [a, b, focus, focused_tab])

    verify(0, 0)
    page.focus("#before")
    page.keyboard.press("Tab")
    verify(0, 0, 0)
    for key, index in (("ArrowLeft", 3), ("ArrowRight", 0), ("ArrowRight", 1),
                       ("End", 3), ("Home", 0), ("ArrowLeft", 3), ("ArrowLeft", 2)):
        page.keyboard.press(key)
        assert page.evaluate("consumed"), key
        verify(index, 0, 0)
    expect(page.locator("#mirror").get_by_role("tabpanel", name="Team")).to_be_visible()
    for modifier in ("ctrlKey", "metaKey", "shiftKey", "altKey"):
        assert page.evaluate('m => key(document.activeElement, "ArrowRight", {[m]:true})', modifier)
        verify(2, 0, 0)
    assert page.evaluate('key(document.activeElement, "ArrowDown")')
    verify(2, 0, 0)
    page.evaluate("""() => {
        const el = document.activeElement;
        el.addEventListener("keydown", ev => ev.preventDefault(), {once:true});
        key(el, "End");
    }""")
    verify(2, 0, 0)
    page.evaluate("apps[0].selectScene(106)")
    verify(2, 0, 0)
    # Exercise consecutive events without allowing an intervening animation frame.
    page.evaluate("""() => {
        let paints = 0;
        apps[0].onFrame = ({rendered}) => { if (rendered) paints++; };
        for (let i = 0; i < 2; i++) {
            key(document.activeElement, "ArrowRight");
            const stops = tabs(mirror).filter(el => el.tabIndex === 0);
            if (stops.length !== 1 || stops[0] !== document.activeElement)
                throw Error("Stale Tab stop before paint");
        }
        apps[0].stepNow(performance.now());
        apps[0].onFrame = null;
        if (paints !== 1) throw Error("Expected one batched presentation");
    }""")
    verify(0, 0, 0)
    page.keyboard.press("End")
    page.keyboard.press("ArrowLeft")
    verify(2, 0, 0)
    page.keyboard.press("Tab")
    expect(page.locator("#between")).to_be_focused()
    verify(2, 0)
    page.keyboard.press("Tab")
    verify(2, 0, 1)
    page.keyboard.press("ArrowLeft")
    verify(2, 3, 1)
    page.keyboard.press("Tab")
    expect(page.locator("#after")).to_be_focused()
    verify(2, 3)
    page.keyboard.press("Shift+Tab")
    verify(2, 3, 1)

    point = page.evaluate("""() => {
        const {x,y,w,h} = apps[0].inspect(ids[0][1]).bounds;
        return {x:x+w/2, y:y+h/2};
    }""")
    page.locator("#first").click(position=point)
    verify(1, 3, 0)
    page.locator("#first").click(position={"x": 20, "y": 230})
    verify(1, 3)
    assert page.evaluate("apps[0].select(ids[0][2])")
    verify(2, 3, 0)
    assert page.evaluate("apps[0].focus(ids[0][0])")
    verify(2, 3, 0, 0)
    page.keyboard.press("ArrowRight")
    verify(1, 3, 0)
    assert page.evaluate("apps[0].activate(ids[0][2])")
    verify(2, 3, 0)
    assert page.evaluate("apps[0].activate(ids[0][2])")
    verify(2, 3, 0)

    for change in ("scene", "destroy"):
        page.evaluate("""change => {
            const api = apps[0], old = tabs(mirror)[2];
            if (change === "scene") {
                api.selectScene(101);
                api.stepNow(performance.now());
                if (first.tabIndex !== 0 || !key(old, "ArrowLeft"))
                    throw Error("Stale tab handling after scene change");
                api.selectScene(106);
                api.stepNow(performance.now());
            } else {
                api.destroy();
                if (first.tabIndex !== 0 || !key(old, "ArrowLeft"))
                    throw Error("Stale tab handling after destroy");
                apps[0] = mountFirst();
            }
            if (old.isConnected) throw Error("Stale tab retained");
            apps[0].setPropI32(9, 2);
            apps[0].stepNow(performance.now());
            // Deliver a stale event through the live listener, with a reused ID.
            tabs(mirror)[2].after(old);
            old.focus();
            if (!key(old, "ArrowRight")) throw Error("Stale tab consumed key");
            old.remove();
        }""", change)
        verify(2, 3)
        page.focus("#before")
        page.keyboard.press("Tab")
        verify(2, 3, 0)
    page.evaluate("apps.forEach(api => api.destroy())")
    assert page.evaluate('first.tabIndex === 0 && !second.hasAttribute("tabindex")')
    assert not errors, errors
    page.close()
    print(width, variant, "tab navigation passed")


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
