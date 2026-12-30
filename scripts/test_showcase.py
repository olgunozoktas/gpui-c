"""Showcase history, keyboard, remounts, agent state and restricted actions."""
import shutil
import threading
from http.server import ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import expect, sync_playwright
from serve_static import make_handler
from showcase import SCENES


def check(browser, url, width):
    page = browser.new_page(viewport={"width":width, "height":880})
    page.set_default_timeout(10000)
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    tabs = page.get_by_role("tab")
    parity = page.locator("#btn-run-parity")

    def selected(i, ready=True):
        expect(tabs.nth(i)).to_have_attribute("aria-selected", "true")
        expect(page.locator("#scene-panel")).to_have_attribute("aria-labelledby", "scene-" + SCENES[i][0])
        page.wait_for_function("""([i, ready]) => {
          const inst = window.__gpuiDocs?.instance;
          const active = ready ? inst?.sceneId === i : !inst;
          const tabs = [...document.querySelectorAll('[data-scene-tab]')];
          return active && tabs.every((el,j) => el.tabIndex === (i === j ? 0 : -1) &&
            JSON.parse(el.dataset.gpuiState || '{}').selected === (i === j)) &&
            [...document.querySelectorAll('[data-scene-action]')].every(el =>
              el.hidden === (Number(el.dataset.scene) !== i) && el.disabled === (el.hidden || !ready)
              && JSON.parse(el.dataset.gpuiState || '{}').disabled === el.disabled);
        }""", arg=[i,ready])
        if ready:
            expect(page.locator("canvas")).to_have_attribute("data-gpui-scene", str(i))
        assert parity.is_enabled() == ready
        assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")

    pending = []
    page.route("**/*.wasm*", lambda route: pending.append(route))
    page.goto(url + "?variant=scalar#scene=editor", wait_until="domcontentloaded")
    selected(2, False)
    tabs.nth(2).press("ArrowRight")
    selected(3, False)
    expect(tabs.nth(3)).to_be_focused()
    expect(page.locator("#variant-toggle")).to_be_disabled()
    assert len(pending) == 1
    pending.pop().continue_()
    selected(3)
    expect(page.locator("canvas")).to_have_attribute("data-capture-wheel", "1")
    page.unroute("**/*.wasm*")
    for key, i in (("End",5), ("ArrowRight",0), ("ArrowLeft",5), ("Home",0), ("ArrowRight",1)):
        page.keyboard.press(key)
        selected(i)
        expect(tabs.nth(i)).to_be_focused()
    page.go_back()
    selected(0)
    page.go_forward()
    selected(1)
    page.reload()
    selected(1)
    for i, (slug, _, _, _) in enumerate(SCENES):
        tabs.nth(i).click()
        selected(i)
        assert page.url.endswith("?variant=scalar#scene=" + slug)
        assert page.evaluate("document.querySelectorAll('[data-scene-action]:enabled').length") == {1:5,2:2}.get(i,0)
    tabs.nth(2).click()
    selected(2)
    page.locator('[data-scene-action="13"]').click()
    page.locator('[data-scene-action="12"]').click()
    page.locator("#scene-panel summary").click()
    page.wait_for_function("""() => window.__gpuiDocs.instance.measureHash &&
        JSON.parse(document.querySelector('#scene-panel summary').dataset.gpuiState).expanded""")
    page.route("**/*.wasm*", lambda route: route.abort())
    page.locator("#variant-toggle").click()
    expect(page.locator("#demo-error")).to_be_visible()
    selected(2, False)
    tabs.nth(1).click()
    selected(1, False)
    page.unroute("**/*.wasm*")
    page.locator("#variant-toggle").click()
    selected(1)
    page.goto(url + "#scene=invalid")
    selected(0)
    assert not errors, errors
    page.close()
    print(width, "Showcase OK", flush=True)


if __name__ == "__main__":
    class Handler(make_handler(str(Path(__file__).resolve().parents[1] / "_site"), "/gpui-c/")):
        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        for width in (320, 390, 1360):
            check(browser, f"http://127.0.0.1:{server.server_port}/gpui-c/showcase/", width)
        browser.close()
        server.shutdown()
