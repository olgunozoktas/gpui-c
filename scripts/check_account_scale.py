"""Compare account typography and keyboard reachability at two root font sizes."""
import argparse
import json
import shutil
import threading
from functools import partial
from http.server import ThreadingHTTPServer

from playwright.sync_api import expect, sync_playwright
from test_ui_kit import Handler, ROOT


def visibility(active, step, hidden):
    expect(active).to_be_focused()
    bounds = active.evaluate("""async el => {
      await new Promise(done => requestAnimationFrame(() => requestAnimationFrame(done)));
      const r = el.getBoundingClientRect();
      const bar = document.querySelector('.topbar').getBoundingClientRect();
      return [r.top - Math.max(0, bar.bottom), innerHeight - r.bottom];
    }""")
    if min(bounds) < 0:
        hidden.append([step, active.get_attribute("data-gpui-part"), *bounds])


def probe(page, width, height, theme, root_px, images):
    page.set_viewport_size({"width": width, "height": height})
    page.evaluate("px => document.documentElement.style.fontSize = px + 'px'", root_px)
    if page.locator("html").get_attribute("data-theme") != theme:
        page.locator("#theme-toggle").click()
    account = page.locator("#account")
    result = dict(width=width, height=height, theme=theme, root_px=root_px, modes={})
    for mode, order in (("login", ["email", "password", "reveal", "submit", "recover"]),
                        ("forgot-password", ["email", "submit", "back"])):
        form = account.locator("form")
        expect(form).to_have_attribute("data-gpui-scope", mode)
        email = form.locator("input[type=email]")
        hidden = []
        submit = form.locator("[type=submit]")
        submit.press("Enter")
        visibility(email, "invalid", hidden)
        expect(email).to_have_attribute("aria-invalid", "true")
        if width == 320 and height == 360 and images:
            bar = page.locator(".topbar")
            bar.evaluate("el => el.style.visibility = 'hidden'")
            form.screenshot(path=images / f"{mode}-{theme}-{root_px}.png")
            bar.evaluate("el => el.style.visibility = ''")
        # Start at the field, then let the browser manage scrolling on Tab.
        email.evaluate("e => e.scrollIntoView({block:'center'})")
        for i, part in enumerate(order + order[-2::-1]):
            if i:
                page.keyboard.press("Tab" if i < len(order) else "Shift+Tab")
            active = form.locator(f'[data-gpui-part="{part}"]')
            visibility(active, i, hidden)
            if part == "reveal":
                page.keyboard.press("Space")
                expect(form.locator('[data-gpui-part="password"]')).to_have_attribute(
                    "type", "text" if i < len(order) else "password")
        metrics = form.evaluate("""form => {
          const size = selector => parseFloat(getComputedStyle(form.querySelector(selector)).fontSize);
          const input = form.querySelector('input');
          const box = form.getBoundingClientRect();
          const overflow = [...form.querySelectorAll('input,button,label,h2,p,[role=alert]'), form]
            .filter(e => {
              const range = document.createRange();
              range.selectNodeContents(e);
              return e.scrollWidth > e.clientWidth + 1 ||
                (e.matches('button,input') && e.scrollHeight > e.clientHeight + 1) ||
                [...range.getClientRects()].some(r => r.left < box.left-1 || r.right > box.right+1);
            })
            .map(e => e.dataset.gpuiPart);
          return {input:size('input'), label:size('label'), error:size('[role=alert]'),
                  button:size('[type=submit]'), heading:size('h2'), height:input.clientHeight,
                  line:parseFloat(getComputedStyle(input).lineHeight), overflow,
                  nav:size('[data-gpui-part=back],[data-gpui-part=recover]'),
                  reveal:form.querySelector('[data-gpui-part=reveal]') ? size('[data-gpui-part=reveal]') : null,
                  outside:box.left < 0 || box.right > innerWidth};
        }""")
        result["modes"][mode] = dict(**metrics, hidden=hidden)
        email.fill("sample@example.invalid")
        expect(email).to_have_attribute("aria-invalid", "false")
        submit.press("Enter")
        if mode == "login":
            password = form.locator("input[type=password]")
            expect(password).to_have_attribute("aria-invalid", "true")
            visibility(password, "retry", hidden)
        else:
            expect(form.locator("[role=status]")).to_contain_text("Demo complete")
        form.locator(f'[data-gpui-part="{order[-1]}"]').press("Enter")
        visibility(account.locator("input[type=email]"), "switch", hidden)
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--measure-only", action="store_true")
    parser.add_argument("--screenshots", type=str)
    args = parser.parse_args()
    images = ROOT / "build/visual" / args.screenshots if args.screenshots else None
    handler = partial(Handler, directory=str(ROOT / "_site"))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = p.chromium.launch(executable_path=shutil.which("chromium"))
        page = browser.new_page(reduced_motion="reduce")
        page.goto(f"http://127.0.0.1:{server.server_port}/ui-kit/#example-login")
        expect(page.locator("#kit-demo canvas")).to_be_visible()
        runs = [probe(page, w, h, theme, px, images) for w in (320, 390, 1360)
                for h in (360, 820) for theme in ("dark", "light") for px in (16, 32)]
        if not args.measure_only:
            for height in (360, 820):
                page.set_viewport_size({"width": 320, "height": height})
                for px in (16, 32):
                    page.evaluate("px => document.documentElement.style.fontSize = px + 'px'", px)
                    for target in ("login", "login", "forgot-password", "login"):
                        page.locator(f'.kit-jumps [href="#example-{target}"]').click()
                        expect(page.locator("#account form")).to_have_attribute("data-gpui-scope", target)
                        hidden = []
                        visibility(page.locator("#account input[type=email]"), target, hidden)
                        assert not hidden, (height, px, hidden)
        print(json.dumps({"chromium": browser.version, "runs": runs}, indent=2))
        browser.close()
        server.shutdown()
    if not args.measure_only:
        for row in runs:
            for m in row["modes"].values():
                assert not (m["overflow"] or m["hidden"] or m["outside"]), row
                assert m["heading"] >= 1.5 * row["root_px"] and m["nav"] == m["label"], row
                assert m["reveal"] in (None, m["error"]), row
                assert m["height"] >= max(44, m["line"] - 1), row
                assert [m[k] for k in ("input", "label", "error", "button")] == [
                    n * row["root_px"] / 16 for n in (16, 14, 13, 14)], row
