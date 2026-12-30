"""Hold the WASM response across early account interaction on the generated site."""
import argparse
import json
import shutil
import threading
from urllib.parse import urlsplit
from functools import partial
from http.server import ThreadingHTTPServer
from playwright.sync_api import expect, sync_playwright
from test_ui_kit import Handler, ROOT


def measure(page):
    return page.locator('#account [data-gpui-part="recover"]').evaluate("""async el => {
        await new Promise(done => requestAnimationFrame(() => requestAnimationFrame(done)));
        const r = el.getBoundingClientRect();
        return {x:r.x+r.width/2, y:r.y+r.height/2, scroll:scrollY,
                top:r.top+scrollY, overflow:document.documentElement.scrollWidth-innerWidth};
    }""")


def probe(browser, url, width, theme, fail, measure_only):
    touch = width < 768
    page = browser.new_page(viewport={"width":width,"height":820}, has_touch=touch,
                            device_scale_factor=2 if touch else 1, reduced_motion="reduce")
    page.set_default_timeout(6000)
    pending = []
    def wasm(url):
        return urlsplit(url).path.endswith(".wasm")

    page.route(wasm, lambda route: pending.append(route))
    with page.expect_request(lambda request: wasm(request.url)):
        page.goto(url+"#example-login", wait_until="domcontentloaded")
    email = page.locator("#account input[type=email]")
    expect(email).to_be_visible()
    page.evaluate("""async () => {
      document.documentElement.style.scrollBehavior = 'auto';
      document.documentElement.style.overflowAnchor = 'none';
      await new Promise(done => requestAnimationFrame(() => requestAnimationFrame(done)));
    }""")
    picker = page.locator("#kit-scene")
    if not measure_only:
        expect(picker).to_be_disabled()
        expect(email).to_be_focused()
        page.keyboard.press("Tab")
        expect(page.locator("#account input[type=password]")).to_be_focused()
        page.keyboard.press("Shift+Tab")
        expect(email).to_be_focused()
        page.keyboard.press("Enter")
        expect(email).to_have_attribute("aria-invalid", "true")
    if theme == "light":
        page.locator("#theme-toggle").click()
    expect(page.locator("html")).to_have_attribute("data-theme", theme)
    email.fill("demo@example.invalid")
    # Measure layout independently of browser scroll compensation.
    for _ in range(5):
        page.evaluate("""() => document.querySelector('#account [data-gpui-part="recover"]')
                      .scrollIntoView({block:'center',behavior:'instant'})""")
        before = measure(page)
        if abs(before["y"] - 410) <= 1:
            break
    assert abs(before["y"] - 410) <= 1, before
    assert len(pending) == 1 and 0 < before["y"] < 820
    if fail:
        pending[0].abort()
        expect(page.locator("#kit-state")).not_to_contain_text("Loading")
        if not measure_only:
            expect(page.locator("#kit-status")).to_contain_text("Renderer unavailable")
            expect(page.locator("#kit-status a")).to_have_attribute("href", "#kit-gallery")
            expect(picker).to_be_disabled()
            expect(page.locator("#kit-demo canvas")).to_have_count(0)
    else:
        pending[0].continue_()
        expect(page.locator("#kit-demo canvas")).to_be_visible()
        if not measure_only:
            expect(page.locator("#kit-demo canvas")).to_have_attribute("data-gpui-component", "slider")
            expect(picker).to_be_enabled()
            expect(page.locator("#kit-state")).to_contain_text('"value": 64')
    after = measure(page)
    expect(email).to_be_focused()
    expect(email).to_have_value("demo@example.invalid")
    (page.touchscreen.tap if touch else page.mouse.click)(before["x"],before["y"])
    hit = page.locator("#account form").get_attribute("data-gpui-scope") == "forgot-password"
    row = dict(width=width, theme=theme, fail=fail, before=before, after=after, hit=hit)
    print(json.dumps(row),flush=True)
    page.close()
    return row


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--measure-only", action="store_true",
                        help="Collect comparable geometry on older sites without the new keyboard and status behavior.")
    args = parser.parse_args()
    ThreadingHTTPServer.request_queue_size = 64
    with ThreadingHTTPServer(("127.0.0.1",0),partial(Handler,directory=str(ROOT/"_site"))) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever,daemon=True).start()
        browser = p.chromium.launch(executable_path=shutil.which("chromium"))
        print(json.dumps({"chromium":browser.version}))
        url = f"http://127.0.0.1:{server.server_port}/ui-kit/"
        results = [probe(browser,url,w,t,f,args.measure_only) for w in (320,390,768,1360)
                   for t in ("dark","light") for f in (False,True)]
        if not args.measure_only:
            page = browser.new_page(viewport={"width":320,"height":820})
            page.route(lambda u: urlsplit(u).path.endswith("/ui-kit/demo.js"), lambda r: r.abort())
            page.goto(url)
            expect(page.locator("#kit-startup")).to_be_visible()
            expect(page.locator("#kit-scene")).to_be_disabled()
            page.close()
        browser.close()
        server.shutdown()
        if not args.measure_only:
            assert all(r["hit"] and max(r["before"]["overflow"], r["after"]["overflow"]) <= 0 and
                   all(abs(r["after"][k]-r["before"][k]) <= 1 for k in ("x","y","top")) for r in results)
