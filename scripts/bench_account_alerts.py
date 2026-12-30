"""Measure whether label, input and linked error fit after native key events."""
import argparse
from functools import partial
from http.server import ThreadingHTTPServer
import json
from pathlib import Path
import shutil
import threading

from playwright.sync_api import expect, sync_playwright
from test_ui_kit import Handler, ROOT


def check(page, target):
    expect(target).to_be_focused()
    return target.evaluate("""async el => {
      await new Promise(done => requestAnimationFrame(() => requestAnimationFrame(done)));
      const alert = document.getElementById(el.getAttribute('aria-describedby'));
      if (!alert?.textContent || !JSON.parse(el.dataset.gpuiState).invalid ||
          el.ariaInvalid !== "true") throw Error("Missing published validation");
      const stage = el.closest('.stage');
      const clip = stage.getBoundingClientRect();
      const top = Math.max(0, document.querySelector('.mast').getBoundingClientRect().bottom,
                           clip.top + stage.clientTop);
      const bottom = Math.min(innerHeight, clip.top + stage.clientTop + stage.clientHeight);
      const field = el.closest('[data-gpui-part=field]').getBoundingClientRect();
      return {above:Math.max(0, Math.ceil(top - field.top - 1)),
              below:Math.max(0, Math.ceil(field.bottom - bottom - 1))};
    }""")


def run(browser, site):
    result = []
    with ThreadingHTTPServer(("127.0.0.1", 0), partial(Handler, directory=str(site))) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        page = browser.new_page(reduced_motion="reduce")
        page.goto(f"http://127.0.0.1:{server.server_port}/ui/account.html")
        form = page.locator("#preview form")
        email = form.locator("input[type=email]")
        expect(email).to_be_visible()
        for width, height in [(320, 240), (320, 360), (390, 360), (1360, 820)]:
            page.set_viewport_size(dict(width=width, height=height))
            for px in (16, 24):
                for nested in (False, True):
                    page.evaluate("""([px,nested]) => {
                      document.documentElement.style.fontSize = px + "px";
                      const stage = document.querySelector('.stage');
                      stage.style.height = nested ? "190px" : "";
                      stage.style.overflow = nested ? "auto" : "";
                    }""", [px, nested])
                    for mode in ("login", "forgot-password"):
                        expect(form).to_have_attribute("data-gpui-scope", mode)
                        email.evaluate("""el => {
                          el.focus({preventScroll:true});
                          el.scrollIntoView({block:'end',behavior:'instant'});
                        }""")
                        page.keyboard.press("Enter")
                        checks = {"submit":check(page, email)}
                        if mode == "login":
                            page.keyboard.press("Tab")
                            checks["tab"] = check(page, form.locator("input[type=password]"))
                            page.keyboard.press("Shift+Tab")
                            checks["back"] = check(page, email)
                        result.append(dict(width=width, height=height, px=px, nested=nested,
                                           mode=mode, checks=checks))
                        action = "recover" if mode == "login" else "back"
                        form.locator(f'[data-gpui-part="{action}"]').click()
        page.close()
        server.shutdown()
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--site", type=Path, default=ROOT / "_site")
    parser.add_argument("--measure-only", action="store_true")
    args = parser.parse_args()
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        cases = run(browser, args.site)
        print(json.dumps(dict(chromium=browser.version, cases=cases)))
        browser.close()
    if not args.measure_only:
        for case in cases:
            assert all(not any(row.values()) for row in case["checks"].values()), case
