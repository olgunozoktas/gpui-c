"""Check atomic Accordion activation, native focus callbacks and scene lifetime."""
import shutil
import threading
from functools import partial
from http.server import ThreadingHTTPServer

from playwright.sync_api import sync_playwright

from test_tab_keys import Handler, SITE


def check(browser, url, width, scalar):
    page = browser.new_page(viewport={"width": width, "height": 850}, has_touch=width < 768)
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.goto(url + "wasm/manifest.json")
    page.set_content("""
        <button id="outside">Outside</button>
        <button id="before">Before</button>
        <canvas id="first"></canvas><div id="mirror"></div>
        <canvas id="second"></canvas>
    """)
    variant = page.evaluate("""async forceScalar => {
        const {loadGpuiWasmModule} = await import("./gpui-c.js");
        const runtime = await loadGpuiWasmModule({forceScalar});
        const mirror = document.getElementById("mirror");
        const opts = {sceneId:107, width:Math.min(innerWidth - 20, 640), height:290};
        const mount = () => runtime.mountCanvas(first, {...opts, a11yRoot:mirror});
        const x = "1020", y = "1021";
        const button = (root, id) => root.querySelector('[data-gpui-id="' + id + '"]');
        const values = api => [api.getProp("expanded"), api.getProp("undo_expanded")];
        function equal(actual, expected, label) {
            if (JSON.stringify(actual) !== JSON.stringify(expected))
                throw Error(label + " expected " + JSON.stringify(expected) +
                            " got " + JSON.stringify(actual));
        }
        function verify(api, root, state, focused = null) {
            equal(values(api), state, "live values");
            equal(JSON.parse(api.canvas.dataset.gpuiBatchActions), ["activateMany"], "discovery");
            equal(api.describe().batchActions, ["activateMany"], "catalog discovery");
            for (const [i,id] of [x,y].entries()) {
                const el = button(root,id), info = api.inspect(id);
                equal(JSON.parse(el.dataset.gpuiBatchActions), ["activateMany"], "button discovery");
                const panel = document.getElementById(el.getAttribute("aria-controls"));
                equal([info.state.expanded, info.state.focused], [state[i], id === focused], id);
                equal(JSON.parse(el.dataset.gpuiState), info.state, "agent metadata");
                equal([el.getAttribute("aria-expanded"), panel.hidden, document.activeElement === el],
                      [String(state[i]), !state[i], id === focused], "DOM " + id);
            }
        }
        const step = api => api.stepNow(performance.now());
        const initial = [true,false], flipped = [false,true];
        // Ordinary commands commit before native callbacks. Each case starts
        // on a new mount so no prior focus or pending paint can mask a failure.
        {
            const api = mount();
            let result;
            button(mirror,x).addEventListener("focusin", () => {
                result = [values(api), api.activate(y)];
            }, {once:true});
            equal(api.activate(x), true, "outer activation");
            equal(result, [[false,false],true], "nested focusin activation");
            equal(document.activeElement === button(mirror,y), true, "nested focusin retained");
            equal(step(api), 1, "nested paint");
            verify(api, mirror, flipped, y);
            equal(step(api), 0, "nested idle");
            api.destroy();
        }
        {
            const api = mount();
            let fresh;
            button(mirror,x).addEventListener("focus", () => {
                api.destroy();
                fresh = mount();
                button(mirror,y).focus();
            }, {once:true});
            equal(api.activate(x), true, "activation before remount");
            equal(api.activate(y), false, "retired mount");
            equal(document.activeElement === button(mirror,y), true, "replacement focus");
            step(fresh);
            verify(fresh, mirror, initial, y);
            equal(step(fresh), 0, "replacement idle");
            fresh.destroy();
        }
        // A committed move needs no second focus call. Normal DOM focus
        // and blur still reach C even after a programmatic transfer.
        {
            const api = mount();
            const native = api.ex, calls = [];
            api.ex = Object.create(native, {gpui_web_focus:{value:(...args) => {
                calls.push(String(args[2]));
                return native.gpui_web_focus(...args);
            }}});
            equal(api.activate(x) && api.activate(y), true, "two ordinary commands");
            equal(calls, [], "no duplicate focus notifications");
            button(mirror,x).focus();
            outside.focus();
            equal(calls, [x,"0"], "native events retained");
            step(api);
            verify(api, mirror, flipped);
            api.destroy();
        }
        // A redirect from outside can prevent all mirror focus events.
        for (const fromHeader of [true,false]) {
            const api = mount();
            const prior = fromHeader ? button(mirror,x) : document.getElementById("before");
            prior.focus();
            equal(document.activeElement === prior, true, "before blur");
            let observed;
            prior.addEventListener("blur", () => {
                observed = values(api);
                outside.focus();
            }, {once:true});
            equal(api.activate(y), true, "activation during redirect");
            equal(observed, [true,true], "blur sees committed state");
            equal(document.activeElement === outside, true, "blur redirect retained");
            equal(step(api), 1, "redirect paint");
            verify(api, mirror, [true,true]);
            equal(step(api), 0, "redirect idle");
            api.destroy();
        }

        const a = mount(), b = runtime.mountCanvas(second, opts);
        verify(a, mirror, initial);
        verify(b, second, initial);
        outside.focus();
        const events = [];
        for (const type of ["focusout","focusin"]) {
            mirror.addEventListener(type, e => events.push([type,e.target.dataset.gpuiId,values(a)]));
        }
        let paints = 0;
        a.onFrame = frame => { if (frame.rendered) paints++; };

        // A valid prefix must never commit when a later target is unavailable.
        function reject(ids, label) {
            equal(a.activateMany(ids), false, label);
            equal(values(a), initial, label + " values");
            equal(document.activeElement === outside, true, label + " focus");
            equal(events, [], label + " transient focus");
            equal(step(a), 0, label + " paint");
        }
        for (const ids of [null, x, [], {0:x,length:1}, [x,1021], [x,null], [x,"01021"],
                           [x,"1030"], [x,,y], [x,{}], [x,""], [x,"bad",x]])
            reject(ids, JSON.stringify(ids));
        const throwing = [x,y];
        Object.defineProperty(throwing, 1, {get() { throw Error("unreadable ID"); }});
        reject(throwing, "throwing getter");
        const one = button(mirror,x), two = button(mirror,y);
        two.setAttribute("aria-disabled", "true");
        reject([y,y,x], "disabled even-count member");
        two.removeAttribute("aria-disabled");
        for (const [el, prop] of [[two,"disabled"], [one,"disabled"],
                                  [two.parentElement,"hidden"], [mirror,"inert"]]) {
            el[prop] = true;
            reject([x,y], prop);
            el[prop] = false;
        }
        one.style.display = "none";
        reject([x,y], "unrendered target");
        one.style.display = "";
        first.remove();
        reject([x,y], "missing canvas");
        mirror.before(a.canvas);
        const modal = document.body.appendChild(document.createElement("dialog"));
        modal.showModal();
        equal(a.activateMany([x,y]),false,"native modal exclusion");
        equal(values(a),initial,"modal rejection atomic");
        const host = document.body.appendChild(document.createElement("div"));
        const inner = host.attachShadow({mode:"open"}).appendChild(document.createElement("dialog"));
        inner.showModal();
        equal(a.activateMany([x]),false,"stacked shadow modal");
        modal.close();
        equal(a.activateMany([y]),false,"focused shadow modal");
        inner.close();
        host.remove();
        modal.remove();
        outside.focus();
        for (const [seen,odd,last] of [[0,0,x],[4,0,x],[1,2,x],[3,4,y],[1,1,y],[3,1,"1030"]]) {
            if (a.ex.gpui_web_accordion_batch(a.handle,seen,odd,BigInt(last)) >= 0)
                throw Error("Invalid WASM mask accepted");
            equal(values(a),initial,"invalid mask");
        }
        const clone = two.cloneNode(true);
        two.replaceWith(clone);
        reject([x,y], "detached header with same-ID substitute");
        clone.replaceWith(two);
        mirror.remove();
        reject([x,y], "detached mirror");
        first.after(mirror);
        verify(a, mirror, initial);

        // Compare ordinary synchronous focus events with explicit coalescing.
        equal(a.activate(x), true, "ordinary first");
        equal(a.activate(y), true, "ordinary last");
        equal(events.splice(0), [["focusin",x,[false,false]], ["focusout",x,flipped],
                                ["focusin",y,flipped]], "ordinary order");
        equal(a.activateMany(Object.freeze([y,x,y,x,y,x])), true, "odd counts");
        equal(events.splice(0), [["focusout",y,initial], ["focusin",x,initial]], "batch order");
        equal(a.activateMany([x,y,x,y]), true, "even counts");
        equal(events.splice(0), [["focusout",x,initial], ["focusin",y,initial]], "even focus");
        equal(a.activateMany([x,x,y]), true, "mixed counts");
        equal(events, [], "already focused");
        equal(values(a), [true,true], "mixed values");
        equal(paints, 0, "intermediate paint");
        equal(step(a), 1, "presentation");
        equal(paints, 1, "shared frame");
        equal(step(a), 0, "follow-up");
        verify(a, mirror, [true,true], y);
        verify(b, second, initial);

        // The host's focus decision and any nested command must survive return.
        one.addEventListener("focus", () => outside.focus(), {once:true});
        equal(a.activateMany([y,x]), true, "redirect");
        equal(document.activeElement === outside, true, "redirect retained");
        step(a);
        verify(a, mirror, [false,false]);
        let nested;
        two.addEventListener("focus", () => { nested = a.activate(x); }, {once:true});
        equal(a.activateMany([x,y]), true, "outer batch");
        equal(nested, true, "nested activation");
        equal(document.activeElement === one, true, "nested focus");
        step(a);
        verify(a, mirror, flipped, x);
        equal(b.activateMany([y]), true, "fallback batch");
        step(a);
        step(b);
        verify(a, mirror, flipped);
        verify(b, second, [true,true], y);

        // IDs can be reused after a round trip, but the pending action cannot.
        const changing = [x,y];
        Object.defineProperty(changing, 1, {get() {
            a.selectScene(101);
            step(a);
            equal(first.hasAttribute("data-gpui-batch-actions"), false, "unsupported metadata");
            equal(a.activateMany(["1003"]), false, "unsupported scene");
            equal(a.inspect("1003").state.checked, false, "checkbox untouched");
            a.selectScene(107);
            step(a);
            return y;
        }});
        equal(a.activateMany(changing), false, "scene replaced during validation");
        equal(one.isConnected, false, "old control retired");
        step(a);
        verify(a, mirror, flipped);
        verify(b, second, [true,true], y);
        a.destroy();
        equal(first.hasAttribute("data-gpui-batch-actions"), false, "destroy metadata");
        const replacement = mount();
        equal(a.activateMany([x]), false, "destroyed instance");
        step(replacement);
        verify(replacement, mirror, initial);
        verify(b, second, [true,true], y);
        replacement.destroy();
        b.destroy();
        return runtime.meta.variant;
    }""", scalar)
    assert variant == ("scalar" if scalar else "simd128"), variant
    assert not errors, errors
    page.close()
    print(width, variant, "accordion batch activation passed")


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
