"""Responsive browser probes, not a substitute for real devices."""
import argparse
import json
import shutil
import threading
from functools import partial
from http.server import ThreadingHTTPServer
from playwright.sync_api import expect, sync_playwright
from test_ui_kit import Handler, ROOT


def probe(browser, url, width, mobile):
    page = browser.new_page(viewport={"width":width, "height":820},
                            has_touch=mobile, device_scale_factor=2 if mobile else 1,
                            reduced_motion="reduce")
    page.set_default_timeout(6000)
    page.goto(url + "#example-login")
    # The asynchronous panel sits above the forms and can move the tap target.
    expect(page.locator("#kit-demo canvas")).to_be_visible()
    account = page.locator("#account")
    submit = account.locator('[type="submit"]')
    expect(submit).to_be_visible()
    records = []
    for turn in range(2):
        if turn:
            page.locator("#theme-toggle").click()
        for action in ("recover", "back"):
            (submit.tap if mobile else submit.click)()
            expect(account.locator("input[type=email]")).to_be_focused()
            expect(account.locator('[aria-invalid=true]').first).to_be_visible()
            data = account.evaluate("""host => {
              const form = host.querySelector('form');
              const button = form.querySelector('[type=submit]');
              const aside = host.querySelector('[data-gpui-part=aside]').getBoundingClientRect();
              const main = host.querySelector('[data-gpui-part=main]').getBoundingClientRect();
              return {mode:form.dataset.gpuiScope, theme:host.closest('.gk').dataset.mode,
                stacked:main.top >= aside.bottom - 1, height:button.offsetHeight,
                overflow:[host,form,...form.querySelectorAll('button,input,[role=alert]')]
                  .some(e=>e.scrollWidth>e.clientWidth+1)};
            }""")
            assert not data["overflow"] and data["height"] >= 40, (width,data)
            if width <= 390 or width >= 1360:
                assert data["stacked"] == mobile, data
            records.append(data)
            link = account.locator(f'[data-gpui-part="{action}"]')
            (link.tap if mobile else link.click)()
            expected = "forgot-password" if action == "recover" else "login"
            expect(account.locator("form")).to_have_attribute("data-gpui-scope", expected)
    print(json.dumps({"engine":browser.version,"width":width,"touch":mobile,"cases":records}),flush=True)
    page.close()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", choices=["chromium","webkit","firefox"], default="chromium")
    engine = parser.parse_args().engine
    with ThreadingHTTPServer(("127.0.0.1",0),partial(Handler,directory=str(ROOT/"_site"))) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever,daemon=True).start()
        try:
            browser = getattr(p,engine).launch(executable_path=shutil.which("chromium") if engine=="chromium" else None)
            for width in (320,390,768,1360):
                probe(browser, f"http://127.0.0.1:{server.server_port}/ui-kit/",width,width<768)
            browser.close()
        finally:
            server.shutdown()
