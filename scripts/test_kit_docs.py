"""Exercise the independent UI kit docs under a nested Pages prefix."""
import argparse
import hashlib
import json
import shutil
import tempfile
import threading
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import unquote, urlsplit
from zipfile import ZipFile

from playwright.sync_api import expect, sync_playwright

from export_kit import GROUPS
from verify_kit import PUBLIC, verify

ROOT = Path(__file__).resolve().parents[1]
PREVIEWS = {
    "tasks": ".gk-tasks",
    "projects": ".gk-projects",
    "invitations": ".gk-invitations",
    "settings": ".gk-settings",
    "app-shell": ".gk-app-root",
    "account": ".gk-account",
    "split-layout": ".gk-split",
    "date-range-picker": ".gk-period",
}


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def check_width(page):
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth"), page.url


def check_links(page, base, site):
    for link in page.locator("a[href], link[href], script[src], img[src]").evaluate_all(
        "els => els.map(el => el.getAttribute('href') ?? el.getAttribute('src'))"
    ):
        url = urlsplit(link)
        if url.scheme in ("https", "mailto", "data"):
            continue
        assert link and not link.startswith("/") and not url.scheme, (page.url, link)
        resolved = page.evaluate("href => new URL(href, document.baseURI).href", link)
        assert resolved.startswith(base), (page.url, resolved)
        target = site / unquote(urlsplit(resolved[len(base):]).path)
        if target.is_dir():
            target /= "index.html"
        assert target.is_file(), (page.url, link)


def check_search(page):
    search = page.locator("#search")
    search.click()
    dialog = page.get_by_role("dialog")
    field = dialog.locator("input")
    expect(field).to_be_focused()
    field.fill("task")
    target = dialog.locator('a[href$="tasks.html"]')
    expect(target).to_be_visible()
    expect(dialog.locator('a[href$="projects.html"]')).to_be_hidden()
    field.press("Escape")
    expect(dialog).to_be_hidden()
    search.press("Enter")
    field.fill("task")
    target.press("Enter")
    page.wait_for_url("**/tasks.html")
    board = page.locator("#preview .gk-tasks")
    board.locator('[data-gpui-action="add"]').first.click()
    title = board.locator(".gk-task-editor input")
    expect(title).to_be_focused()
    title.fill("Review component docs")
    title.press("Enter")
    expect(board.get_by_role("button", name="Review component docs", exact=True)).to_be_focused()
    check_width(page)


def check_detail(page, slug):
    preview = page.locator("#preview")
    component = preview.locator(PREVIEWS[slug]).first
    source = page.locator("#source-code")
    expect(component).to_be_visible()
    expect(source).to_be_hidden()
    page.locator("#show-code").click()
    expect(preview).to_be_hidden()
    expect(source).to_be_visible()
    check_width(page)
    snippet = source.text_content().strip()
    assert snippet and "import" in snippet, slug
    page.evaluate("navigator.clipboard.writeText('')")
    page.locator("#copy-code").click()
    page.wait_for_function("async code => (await navigator.clipboard.readText()).trim() === code",
                           arg=snippet)
    page.locator("#show-preview").press("Enter")
    expect(source).to_be_hidden()
    expect(component).to_be_visible()


def check(browser, base, site, width):
    context = browser.new_context(viewport={"width": width, "height": 900},
                                  permissions=["clipboard-read", "clipboard-write"],
                                  service_workers="block")
    errors = []

    def restrict(route):
        request = route.request
        if request.url.startswith(base) and request.method == "GET" and not urlsplit(request.url).path.endswith(".wasm"):
            route.continue_()
        else:
            errors.append(("Unexpected request", request.method, request.url))
            route.abort()

    context.route("**/*", restrict)
    page = context.new_page()
    page.set_default_timeout(5000)
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.on("requestfailed", lambda req: errors.append((req.url, req.failure)))
    page.on("response", lambda res: errors.append((res.url, res.status)) if res.status >= 400 else None)
    page.goto(base)
    check_width(page)
    check_links(page, base, site)
    html = page.locator("html")
    initial = html.get_attribute("data-theme")
    assert initial in ("light", "dark"), initial
    for theme in ("dark" if initial == "light" else "light", initial):
        page.locator("#theme").click()
        expect(html).to_have_attribute("data-theme", theme)
    check_search(page)
    for path in sorted(site.glob("*.html")):
        page.goto(base + path.name)
        check_links(page, base, site)
        if path.stem in GROUPS:
            check_detail(page, path.stem)
        check_width(page)
        assert not errors, (width, page.url, errors)
    context.close()
    print(f"UI kit docs passed at {width}px with {len(GROUPS)} live previews")


def run(site):
    assert PREVIEWS.keys() == GROUPS.keys()
    for slug in ("index", *GROUPS):
        assert (site / (slug + ".html")).is_file(), slug
    hashes = verify()
    source = site / "src"
    data = json.loads((source / "registry.json").read_text())
    assert data["groups"] == GROUPS
    assert set(data["files"]) == {*PUBLIC, "README.md", "package.json"}
    for name, digest in data["files"].items():
        actual = hashlib.sha256((source / name).read_bytes()).hexdigest()
        assert actual == digest == hashes[name], name
    for slug, files in {**GROUPS, "source": data["files"]}.items():
        with ZipFile(site / (slug + ".zip")) as archive:
            names = {Path(entry).name: entry for entry in archive.namelist()}
            for name in {*files, "LICENSE"}:
                assert archive.read(names[name]) == (source / name).read_bytes(), (slug, name)

    with tempfile.TemporaryDirectory() as tmp, sync_playwright() as playwright:
        nested = Path(tmp) / "example/ui"
        shutil.copytree(site, nested)
        with ThreadingHTTPServer(("127.0.0.1", 0), partial(Handler, directory=tmp)) as server:
            threading.Thread(target=server.serve_forever, daemon=True).start()
            try:
                browser = playwright.chromium.launch(executable_path=shutil.which("chromium"))
                for width in (390, 1360):
                    check(browser, f"http://127.0.0.1:{server.server_port}/example/ui/", nested, width)
                browser.close()
            finally:
                server.shutdown()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--site", type=Path, default=ROOT / "_site/ui")
    run(parser.parse_args().site)
