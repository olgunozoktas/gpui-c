"""Check the native field tabs and count gallery PNG bodies over loopback."""
import argparse
import hashlib
import json
import shutil
import threading
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlsplit

from playwright.sync_api import expect, sync_playwright

from test_platform_guides import Handler, SITE

HOSTS = {"linux": 3, "windows": 3, "macos": 1, "android": 1, "ios": 2}


class Requests(Handler):
    def do_GET(self):
        self.server.paths.append(self.path)
        super().do_GET()


def check(page, host, theme):
    tab = page.locator("#tab-" + host)
    expect(tab).to_have_attribute("aria-selected", "true")
    expect(page.locator(".field-panel:visible")).to_have_id("field-" + host)
    assert tab.get_attribute("data-gpui-id") == "field-tab-" + host
    assert page.locator(".field-tabs a").evaluate_all("""(tabs, host) =>
        tabs.length === 5 && tabs.every(tab => {
            const active = tab.id === "tab-" + host;
            const panel = document.getElementById(tab.getAttribute("aria-controls"));
            return tab.getAttribute("aria-selected") === String(active)
                && JSON.parse(tab.dataset.gpuiState).selected === active
                && panel.id === tab.hash.slice(1) && panel.hidden !== active
                && panel.getAttribute("aria-labelledby") === tab.id;
        })""", host)
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    frames = page.locator(".field-panel:visible img[data-dark]")
    expect(frames).to_have_count(HOSTS[host])
    return frames.evaluate_all("""async (frames, theme) => Promise.all(frames.map(async img => {
        img.loading = 'eager';
        await img.decode();
        const link = img.closest("a");
        const fixed = img.dataset.dark === img.dataset.light;
        if (!img.alt || link.href !== img.src || img.getAttribute('src') !== img.dataset[theme]
            || link.dataset.gpuiTheme !== (fixed ? 'fixed' : theme)
            || img.naturalWidth !== +img.getAttribute('width')
            || img.naturalHeight !== +img.getAttribute('height')
            || img.clientWidth < 1 || img.clientWidth > img.closest('figure').clientWidth + 1)
            throw Error(img.src);
        return link.pathname + link.search;
    }))""", theme)


def measure(browser, server, url, theme, start):
    page = browser.new_page(viewport={"width": 1360, "height": 900})
    page.add_init_script(f"localStorage.setItem('gk-docs-theme','{theme}')")
    server.paths.clear()
    page.goto(url + "#field-" + start)
    paths = check(page, start, theme)
    gallery = set(page.locator(".field-frames img").evaluate_all("""imgs =>
        imgs.flatMap(i => [i.dataset.dark, i.dataset.light].map(src => {
            const u = new URL(src, location.href);
            return u.pathname + u.search;
        }))"""))

    def gets():
        return sorted(p for p in server.paths if p in gallery)

    assert gets() == sorted(paths), (gets(), paths)
    size = 0
    for path in paths:
        file = urlsplit(path)
        body = (SITE / file.path.lstrip("/")).read_bytes()
        assert file.query == "v=" + hashlib.sha256(body).hexdigest()[:12]
        size += len(body)
    for host in HOSTS:
        if host != start:
            page.locator("#tab-" + host).click()
            paths.extend(check(page, host, theme))
    assert gets() == sorted(paths)
    for host in HOSTS:
        page.locator("#tab-" + host).click()
        check(page, host, theme)
    extra = len(gets()) - len(paths)
    assert extra == 0 and not any(".wasm" in p for p in server.paths)
    page.close()
    print(start, theme, size, flush=True)
    return dict(cold_png_gets=HOSTS[start], cold_png_bytes=size, revisit_gets=extra)


def navigation(browser, url, width):
    page = browser.new_page(viewport={"width": width, "height": 800}, has_touch=True)
    page.goto(url + "#field-ios")
    check(page, "ios", "dark")
    page.locator("#tab-ios").focus()
    page.keyboard.press("ArrowRight")
    expect(page.locator("#tab-linux")).to_be_focused()
    check(page, "ios", "dark")
    page.keyboard.press("Space")
    check(page, "linux", "dark")
    page.keyboard.press("End")
    page.keyboard.press("Enter")
    check(page, "ios", "dark")
    page.go_back()
    check(page, "linux", "dark")
    page.go_forward()
    check(page, "ios", "dark")
    page.locator("#theme-toggle").tap()
    for host in HOSTS:
        page.locator("#tab-" + host).tap()
        check(page, host, "light")
    page.reload()
    check(page, "ios", "light")
    page.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--report", type=Path)
    args = parser.parse_args()
    with ThreadingHTTPServer(("127.0.0.1", 0), partial(Requests, directory=str(SITE))) as server, sync_playwright() as p:
        server.paths = []
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = p.chromium.launch(executable_path=shutil.which("chromium"))
        url = f"http://127.0.0.1:{server.server_port}/components/field/"
        for width in (320, 390, 1360):
            navigation(browser, url, width)
        page = browser.new_page(java_script_enabled=False)
        page.goto(url + "#field-ios")
        expect(page.locator(".field-panel:visible")).to_have_count(5)
        expect(page.locator(".field-frames img[src]:visible")).to_have_count(10)
        for key in ("appkit", "android-account", "short-windows", "portable-edits", "field-code", "field-api"):
            expect(page.locator("#" + key)).to_have_count(1)
        page.close()
        page = browser.new_page(viewport={"width": 320, "height": 480})
        page.route("**/views.js*", lambda route: route.abort())
        page.goto(url)
        fallback = page.locator(".field-frames a span:visible")
        expect(fallback).to_have_count(10)
        assert fallback.evaluate_all("links => links.every(l => l.getBoundingClientRect().height >= 44)")
        page.close()
        report = dict(chromium=browser.version, viewport=[1360, 900],
                      scope="Gallery PNG bodies only. Fresh context per start. Decode all active images, visit other tabs, revisit all five.")
        for theme in ("dark", "light"):
            report[theme] = {host: measure(browser, server, url, theme, host) for host in HOSTS}
        browser.close()
        server.shutdown()
    if args.report:
        args.report.write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()
