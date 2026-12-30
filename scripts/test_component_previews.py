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


def check_virtual_list(page):
    expect(page.locator(".inspector")).not_to_have_attribute("open", "")
    listing = page.locator('[data-gpui-mirror][role="list"]')
    expect(listing).to_have_count(1)
    expect(listing).to_be_visible()
    expect(listing).to_have_attribute("data-range", "Rows 1–9 of 1,000,000")
    list_id = listing.get_attribute("data-gpui-id")
    limits = listing.evaluate("""el => {
        const api = window.__gpuiDocs.instance, id = el.dataset.gpuiId;
        const verify = (ok, message) => { if (!ok) throw Error(message); };
        function snapshot() {
            api.stepNow(performance.now());
            const info = api.inspect(id), s = info.state;
            verify(info.role === "list" && !s.disabled && s.focused && document.activeElement === el,
                   "List lost focus");
            verify(JSON.stringify(s) === el.dataset.gpuiState, "List state mismatch");
            verify(s.rowCount === 1000000 && s.rowHeight === 24 &&
                   s.maxOffset === s.rowCount * s.rowHeight - info.bounds.h, "Invalid list dimensions");
            verify(s.firstRow === Math.floor(s.offset/s.rowHeight) &&
                   s.endRow === Math.ceil((s.offset + info.bounds.h)/s.rowHeight), "Incorrect visible rows");
            const rows = [...el.querySelectorAll(':scope > [role=listitem][data-gpui-mirror]')];
            verify(rows.length === s.endRow - s.firstRow, "List children must match the visible range");
            rows.forEach((row, i) => {
                const index = s.firstRow + i, entry = api.inspect(row.dataset.gpuiId);
                verify(entry.role === "listitem" && entry.parentId === id && row.dataset.gpuiParentId === id &&
                       entry.bounds.y >= info.bounds.y && entry.bounds.h > 0 &&
                       entry.bounds.y + entry.bounds.h <= info.bounds.y + info.bounds.h &&
                       entry.state.index === index && !entry.actions.length &&
                       row.getAttribute("aria-posinset") === String(index + 1) &&
                       row.getAttribute("aria-setsize") === String(s.rowCount), "Invalid row " + index);
            });
            return {s, rows};
        }
        const actions = api.inspect(id).actions;
        verify(["focus", "scrollBy", "scrollToRow"].every(a => actions.includes(a)) &&
               !actions.includes("activate") && api.focus(id), "Missing list actions");
        const {s, rows} = snapshot();
        verify(s.offset === 0, "List did not start at the top");
        const first = rows[0], staleId = first.dataset.gpuiId;
        for (const bad of [NaN, Infinity, -Infinity, "1", null, undefined]) {
            verify(!api.scrollBy(id, bad) && !api.scrollToRow(id, bad), "Invalid number accepted");
        }
        for (const bad of [-1, 1.5, s.rowCount])
            verify(!api.scrollToRow(id, bad), "Invalid row accepted");
        verify(!api.scrollBy(staleId, 1) && !api.scrollToRow(staleId, 1) && snapshot().s.offset === 0,
               "Invalid request changed the offset");
        verify(api.scrollBy(id, s.rowHeight + 0.5) && snapshot().s.offset === s.rowHeight + 0.5,
               "Fractional offset lost");
        verify(api.scrollToRow(id, 12345) && snapshot().s.offset === 12345 * s.rowHeight,
               "Middle row alignment");
        verify(!first.isConnected && api.inspect(staleId) === null && !api.focus(staleId) &&
               !api.activate(staleId), "Detached row still actionable");
        verify(api.scrollToRow(id, s.rowCount - 1) && snapshot().s.offset === s.maxOffset,
               "Last row should clamp to the viewport");
        verify(api.scrollBy(id, -0.25) && api.scrollBy(id, -0.25) &&
               snapshot().s.offset === s.maxOffset - 0.5 && api.getProp("scroll") === s.maxOffset - 0.5, "High offset precision lost");
        verify(api.scrollBy(id, -s.maxOffset - 50), "Negative scroll rejected");
        const top = snapshot();
        verify(top.s.offset === 0 && top.rows[0].dataset.gpuiId === staleId, "Unstable first row ID");
        const {runtime} = window.__gpuiDocs;
        const canvas = document.createElement("canvas");
        const other = runtime.mountCanvas(canvas, {sceneId:110, width:320, height:320});
        try {
            verify(other.scrollToRow(id, 800000), "Second instance rejected jump");
            other.stepNow(performance.now());
            verify(other.inspect(id).state.firstRow === 800000 && api.inspect(id).state.firstRow === 0,
                   "Virtual list state leaked between instances");
            other.resize(320, 160);
            verify(other.scrollToRow(id, 999999), "Jump after resize failed");
            other.stepNow(performance.now());
            verify(other.inspect(id).state.endRow === 1000000, "Resize used stale scroll limits");
            other.resize(320, 1600);
            other.scrollToRow(id, 100);
            other.scrollBy(id, 23);
            other.stepNow(performance.now());
            const tall = other.inspect(id).state;
            verify(tall.endRow - tall.firstRow === 64 &&
                   canvas.querySelectorAll('[role=listitem]').length === 64, "Tall list truncated");
            other.triggerAction(1);
            other.stepNow(performance.now());
            verify(other.inspect(id).state.offset === 0, "Reset failed");
            other.selectScene(101);
            verify(!other.scrollBy(id, 1) && !other.scrollToRow(id, 1), "Stale scene accepted list action");
        } finally { other.destroy(); }
        verify(other.inspect(id) === null && !other.scrollBy(id, 1), "Destroyed list accepted action");
        return s;
    }""")
    for key in ("ArrowDown", "End", "PageUp", "Home"):
        expect(listing).to_be_focused()
        page.keyboard.press(key)
        offset = page.evaluate("""id => {
            const api = window.__gpuiDocs.instance;
            api.stepNow(performance.now());
            return api.inspect(id).state.offset;
        }""", list_id)
        if key == "PageUp":
            assert 0 < offset < limits["maxOffset"], (key, offset)
        else:
            assert offset == {"ArrowDown": limits["rowHeight"], "End": limits["maxOffset"],
                              "Home": 0}[key], (key, offset)
    expect(listing).to_be_focused()
    page.keyboard.press("Tab")
    page.wait_for_function("id => !window.__gpuiDocs.instance.inspect(id).state.focused", arg=list_id)
    page.keyboard.press("Shift+Tab")
    expect(listing).to_be_focused()
    page.wait_for_function("id => window.__gpuiDocs.instance.inspect(id).state.focused", arg=list_id)


def check_benchmark_link(browser, url, width):
    page = browser.new_page(viewport={"width": width, "height": 900}, reduced_motion="reduce")
    page.goto(url + "performance/#dashboard-idle")
    expect(page.locator("#dashboard-idle + figure svg")).to_have_count(4)
    for _ in range(2):
        page.wait_for_function("""() => {
            const h = document.getElementById("dashboard-idle").getBoundingClientRect();
            return h.top >= document.querySelector(".topbar").getBoundingClientRect().bottom
                && h.bottom <= innerHeight && document.documentElement.scrollWidth <= innerWidth;
        }""", timeout=3000)
        page.locator("#theme-toggle").click()
    page.close()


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
        if c["id"] == "accordion":
            mirror = page.locator(".accordion-layer")
            first, second = mirror.get_by_role("button").nth(0), mirror.get_by_role("button").nth(1)
            expect(first).to_have_attribute("aria-expanded", "true")
            expect(page.locator(".inspector")).not_to_have_attribute("open", "")
            def aligned():
                assert mirror.evaluate("""layer => {
                    const api = window.__gpuiDocs.instance;
                    const box = api.canvas.getBoundingClientRect();
                    return [...layer.querySelectorAll("button")].every(node => {
                        const {x,y,w,h} = api.inspect(node.dataset.gpuiId).bounds;
                        const hit = node.getBoundingClientRect();
                        return Math.abs(hit.x-box.x-x)<1 && Math.abs(hit.y-box.y-y)<1 &&
                            Math.abs(hit.width-w)<1 && Math.abs(hit.height-h)<1;
                    });
                }""")
            aligned()
            first.click()
            expect(page.locator("#ctrl-expanded")).not_to_be_checked()
            aligned()
            second.click()
            expect(page.locator("#ctrl-undo_expanded")).to_be_checked()
            second.press("Space")
            expect(page.locator("#ctrl-undo_expanded")).not_to_be_checked()
            first.press("Enter")
            expect(page.locator("#ctrl-expanded")).to_be_checked()
            aligned()
        if c["id"] == "tabs":
            group = page.get_by_role("tablist", name="Workspace views")
            expect(group).to_be_visible()
            expect(page.locator(".inspector")).not_to_have_attribute("open", "")
            expect(canvas).to_have_attribute("tabindex", "-1")
            assert group.evaluate("""list => {
                const api = window.__gpuiDocs.instance;
                const box = api.canvas.getBoundingClientRect();
                return [...list.children].every(node => {
                    const {x,y,w,h} = api.inspect(node.dataset.gpuiId).bounds;
                    const hit = node.getBoundingClientRect();
                    return Math.abs(hit.x-box.x-x)<1 && Math.abs(hit.y-box.y-y)<1 &&
                        Math.abs(hit.width-w)<1 && Math.abs(hit.height-h)<1;
                });
            }""")
            group.get_by_role("tab", name="Work").focus()
            page.keyboard.press("End")
            expect(group.get_by_role("tab", name="Log")).to_be_focused()
            expect(page.locator("#ctrl-tab")).to_have_value("3")
            page.keyboard.press("Home")
            expect(page.locator("#ctrl-tab")).to_have_value("0")
        page.locator(".inspector summary").click()
        expect(page.locator("#demo-telemetry")).to_contain_text("Self-Test: PASS")
        expect(canvas).to_have_attribute("data-gpui-component", c["id"])
        assert json.loads(canvas.get_attribute("data-gpui-props")) == c["props"]
        assert json.loads(canvas.get_attribute("data-gpui-actions")) == c.get("actions", [])
        assert json.loads(canvas.get_attribute("data-gpui-batch-actions") or "[]") == c.get("batchActions", [])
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
                    (info.role === "cell"
                        ? el.hasAttribute("aria-label") || !info.label || info.label !== el.textContent
                        : info.label !== el.getAttribute("aria-label")) ||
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
        if c["id"] in ("button", "checkbox", "switch", "accordion"):
            assert canvas.evaluate("""(canvas, id) => {
                const api = window.__gpuiDocs.instance;
                const {x,y,w,h} = api.inspect(id).bounds;
                const move = (px,py) => {
                    const rect = canvas.getBoundingClientRect();
                    canvas.dispatchEvent(new PointerEvent("pointermove", {
                        clientX:rect.left + px*rect.width/canvas.width,
                        clientY:rect.top + py*rect.height/canvas.height
                    }));
                    return api.stepNow(performance.now());
                };
                move(1,1);
                if (move(x+w/2,y+h/2) !== 1) return false;
                const node = document.querySelector("[data-gpui-mirror]");
                const state = node.dataset.gpuiState;
                canvas.hidden = true;
                const idle = api.stepNow(performance.now());
                canvas.hidden = false;
                if (idle !== 0 || move(x+w/2+1,y+h/2) !== 0) return false;
                if (node !== document.querySelector("[data-gpui-mirror]") ||
                    state !== node.dataset.gpuiState) return false;
                canvas.dispatchEvent(new PointerEvent("pointerleave"));
                return api.stepNow(performance.now()) === 1;
            }""", ids[0]), c["id"]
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
            assert page.evaluate("""ids => {
                const api = window.__gpuiDocs.instance;
                const step = () => api.stepNow(performance.now());
                if (!api.focus(ids[0])) return false;
                step();
                if (!api.inspect(ids[0]).state.focused || !api.activate(ids[2])) return false;
                step();
                const tab = api.inspect(ids[2]).state;
                const ownsFocus = id => document.activeElement?.dataset.gpuiId === id && api.inspect(id).state.focused;
                if (!ownsFocus(ids[2]) || !tab.selected || api.inspect(ids[0]).state.focused) return false;
                if (!api.focus(ids[0]) || !api.select(ids[2])) return false;
                step();
                if (!ownsFocus(ids[2]) || !api.inspect(ids[2]).state.selected) return false;
                api.setPropI32(9, 2147483647);
                step();
                if (api.getPropI32(9) !== 3 || !api.inspect(ids[3]).state.selected) return false;
                const scene = api.sceneId;
                api.selectScene(0);
                step();
                if (api.getPropI32(9) !== 0) return false;
                api.selectScene(scene);
                api.setPropI32(9, 2);
                step();
                return api.inspect(ids[2]).state.selected && ids.every(id => !api.inspect(id).state.focused);
            }""", ids)
        page.locator(".inspector summary").click()
        assert page.evaluate("document.documentElement.scrollWidth <= innerWidth"), c["id"]
        assert canvas.evaluate("el=>el.clientWidth <= el.parentElement.clientWidth")
        for mode in ("dark", "light"):
            if page.locator("html").get_attribute("data-theme") != mode:
                page.click("#theme-toggle")
            page.evaluate("new Promise(r=>requestAnimationFrame(()=>requestAnimationFrame(()=>r())))")
            if c["id"] == "virtual-list":
                check_virtual_list(page)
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
        if sid == 108:
            layer = page.locator(".dialog-layer")
            layer.get_by_role("button", name="Archive project", exact=True).click()
            layer.get_by_role("button", name="Archive", exact=True).click()
            expect(page.locator("#ctrl-open")).not_to_be_checked()
        if sid in (101,102):
            key = {101:"checked",102:"on"}[sid]
            x = canvas.evaluate("el=>el.width/2")
            canvas.click(position={"x":x, "y":120})
            expect(page.locator("#ctrl-"+key)).not_to_be_checked()
        if sid == 103:
            page.locator("#ctrl-max").fill("50")
            expect(page.locator("#ctrl-value")).to_have_value("50")
        if sid == 110:
            page.evaluate("""() => {
                const api = window.__gpuiDocs.instance;
                const id = document.querySelector('[role=list][data-gpui-mirror]').dataset.gpuiId;
                api.scrollToRow(id, 800000);
                api.scrollBy(id, -0.5);
                api.stepNow(performance.now());
            }""")
            page.click("#btn-share-demo")
            assert "scroll=19199999.5" in page.url
            page.reload()
            page.wait_for_function("""() => window.__gpuiDocs?.instance?.getProp("scroll") === 19199999.5""")
            page.click("#btn-reset-demo")
            expect(page.locator("#ctrl-scroll")).to_have_value("0")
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
            url = f"http://127.0.0.1:{server.server_port}/"
            check(browser, url, width, variant)
            check_benchmark_link(browser, url, width)
        browser.close()
        server.shutdown()
