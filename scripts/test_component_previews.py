"""Exercise every published component in Chromium. Requires Python Playwright."""
import json
import os
import shutil
import threading
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import sync_playwright, expect

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "build" / "visual"
OUT.mkdir(exist_ok=True, parents=True)


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def check(browser, url, width, variant):
    errors = []
    page = browser.new_page(viewport={"width": width, "height": 900}, reduced_motion="reduce")
    page.set_default_timeout(5000)
    page.on("pageerror", lambda err: errors.append(str(err)))
    for c in json.loads((ROOT / "docs/catalog.json").read_text())["components"]:
        if not c["browser_capable"]:
            continue
        page.goto(url + c["route"] + "?variant=" + variant)
        canvas = page.locator("#gpui-demo-canvas")
        page.locator(".inspector summary").click()
        expect(page.locator("#demo-telemetry")).to_contain_text("Self-Test: PASS")
        expect(canvas).to_have_attribute("data-gpui-component", c["id"])
        assert json.loads(canvas.get_attribute("data-gpui-props")) == c["props"]
        assert json.loads(canvas.get_attribute("data-gpui-actions")) == c.get("actions", [])
        state = json.loads(canvas.get_attribute("data-gpui-state"))
        assert all(p["key"] in state for p in c["props"])
        nodes = page.locator("[data-gpui-mirror]")
        assert nodes.evaluate_all("""els => els.every(el => el.dataset.gpuiId &&
            el.dataset.gpuiComponent === el.getAttribute('role') &&
            JSON.parse(el.dataset.gpuiState).disabled === !!el.disabled &&
            (el.tagName !== 'BUTTON' || el.dataset.gpuiAction === 'activate'))""")
        ids = nodes.evaluate_all("els => els.map(el => el.dataset.gpuiId)")
        assert len(ids) == len(set(ids))
        assert nodes.evaluate_all("""els => {
            const api = window.__gpuiDocs.instance;
            if (api.inspect("0-invalid") !== null || api.getProp("unknown") !== null) return false;
            if (!api.describe().props.every(p => typeof api.getProp(p.key) ===
                (p.type === "bool" ? "boolean" : "number"))) return false;
            const canvas = document.getElementById("gpui-demo-canvas");
            return els.every(el => {
                const id = el.dataset.gpuiId, info = api.inspect(id);
                if (!info || info.id !== id || info.role !== el.getAttribute("role") ||
                    info.label !== el.getAttribute("aria-label") ||
                    JSON.stringify(info.state) !== el.dataset.gpuiState ||
                    JSON.stringify(info.actions) !== el.dataset.gpuiActions) return false;
                const {x,y,w,h} = info.bounds, sample = info.color;
                if (!(w > 0 && h > 0) || !sample || sample.x !== Math.floor(x+w/2) ||
                    sample.y !== Math.floor(y+h/2)) return false;
                const pixel = canvas.getContext("2d").getImageData(sample.x,sample.y,1,1).data;
                if (!sample.rgba.every((v,i) => v === pixel[i])) return false;
                return info.actions.length || (!api.activate(id) && !api.focus(id) && !api.setValue(id, 0));
            });
        }"""), c["id"]
        if c["id"] in ("checkbox", "switch", "accordion", "slider", "tabs"):
            assert page.evaluate("""id => {
                const api = window.__gpuiDocs.instance, info = api.inspect(id);
                const {state, actions} = info;
                if (!actions.includes("focus") || !api.focus(id)) return false;
                api.stepNow(performance.now());
                if (!api.inspect(id).state.focused) return false;
                if (info.role === "slider") {
                    if (api.setValue(id, state.max + 1) || !api.setValue(id, 27)) return false;
                    api.stepNow(performance.now());
                    return api.inspect(id).state.value === 27 && api.getProp("value") === 27 &&
                        api.setValue(id, state.value);
                }
                if (info.role === "tab") return api.select(id) && api.select(id);
                const key = "checked" in state ? "checked" : "expanded";
                const method = key === "checked" ? "setChecked" : "setExpanded";
                if (api[method](id, 1) || !api[method](id,!state[key]) || !api[method](id,!state[key]))
                    return false;
                api.stepNow(performance.now());
                if (api.inspect(id).state[key] === state[key] || !api[method](id,state[key])) return false;
                api.stepNow(performance.now());
                return api.inspect(id).state[key] === state[key];
            }""", ids[0]), c["id"]
        if c["id"] in ("badge", "toast"):
            assert nodes.count() == (4 if c["id"] == "badge" else 3)
        if c["id"] in ("checkbox", "switch", "accordion"):
            toggle = nodes.nth(1)
            key = "aria-expanded" if c["id"] == "accordion" else "aria-checked"
            old = toggle.get_attribute(key)
            handle = toggle.element_handle()
            toggle.click()
            expect(toggle).to_have_attribute(key, "false" if old == "true" else "true")
            assert handle.evaluate("el => el.isConnected && el === document.activeElement")
            toggle.press("Space")
            expect(toggle).to_have_attribute(key, old)
        if c["id"] == "button":
            page.locator("#ctrl-disabled").check()
            expect(nodes.first).to_be_disabled()
            assert page.evaluate("""id => {
                const api = window.__gpuiDocs.instance;
                return !api.inspect(id).actions.length && !api.activate(id) && !api.focus(id);
            }""", ids[0])
            page.locator("#ctrl-disabled").uncheck()
            expect(nodes.first).to_be_enabled()
        if c["id"] == "tabs":
            nodes.nth(2).click()
            expect(nodes.nth(2)).to_have_attribute("aria-selected", "true")
            expect(page.locator("#ctrl-tab")).to_have_value("2")
        page.locator(".inspector summary").click()
        assert page.evaluate("document.documentElement.scrollWidth <= innerWidth"), c["id"]
        assert canvas.evaluate("el=>el.clientWidth <= el.parentElement.clientWidth")
        for mode in ("dark", "light"):
            if mode == "light":
                page.click("#theme-toggle")
            page.evaluate("new Promise(r=>requestAnimationFrame(()=>requestAnimationFrame(()=>r())))")
            assert not errors, (c["id"], errors)
            image = canvas.evaluate("""el => {
              const ctx = el.getContext('2d');
              const bytes = ctx.getImageData(0,0,el.width,el.height).data;
              return [new Set(new Uint32Array(bytes.buffer)).size, bytes[0]];
            }""")
            assert image[0] > 16, (c["id"], image)
            if mode == "dark":
                dark = image
            else:
                assert dark != image, (c["id"], image)
            if os.getenv("CAPTURE"):
                page.locator(".studio").screenshot(path=OUT / f'{width}-{c["scene_id"]}-{mode}.png')
        sid = c["scene_id"]
        if sid in (101,102,108):
            key = {101:"checked",102:"on",108:"open"}[sid]
            x = canvas.evaluate("el=>el.width/2")
            if sid == 108:
                x = min(760,canvas.evaluate("el=>el.width"))/2 + min(x-32,220) - 44
            canvas.click(position={"x":x, "y":208 if sid == 108 else 120})
            expect(page.locator("#ctrl-"+key)).not_to_be_checked()
        if sid == 103:
            page.locator("#ctrl-max").fill("50")
            expect(page.locator("#ctrl-value")).to_have_value("50")
        if sid == 110:
            canvas.hover()
            page.mouse.wheel(0, 240)
            expect(page.locator("#ctrl-scroll")).not_to_have_value("0")
        if sid == 116:
            x = 640 if width > 900 else 130
            canvas.click(position={"x":x,"y":50 if width > 900 else 252})
            expect(page.locator("#ctrl-val")).to_have_value("43")
        page.click("#btn-reset-demo")
        page.click("#btn-share-demo")
        expect(page.locator("#btn-share-demo")).to_have_text("URL Updated!")
        print(width, variant, c["id"], flush=True)
    assert not errors, errors
    page.close()


if __name__ == "__main__":
    handler = partial(Handler, directory=str(ROOT / "_site"))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = p.chromium.launch(executable_path=shutil.which("chromium"))
        for width, variant in ((1360, "auto"), (390, "scalar")):
            check(browser, f"http://127.0.0.1:{server.server_port}/", width, variant)
        browser.close()
        server.shutdown()
