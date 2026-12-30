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

from test_scale_history import check_history
from export_kit import GROUPS, agent_registry
from verify_kit import PUBLIC, verify

ROOT = Path(__file__).resolve().parents[1]
PREVIEWS = {
    "rating": '[data-gpui-component="rating"]',
    "range-slider": '[data-gpui-component="range-slider"]',
    "directory": '[data-gpui-scope="directory"]',
    "inbox": ".gk-inbox",
    "tasks": ".gk-tasks",
    "projects": ".gk-projects",
    "invitations": ".gk-invitations",
    "settings": ".gk-settings",
    "app-shell": ".gk-app-root",
    "account": ".gk-account",
    "split-layout": ".gk-split",
    "combobox": ".gk-combobox",
    "otp-input": ".gk-otp",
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
    menu = page.locator("#menu")
    if menu.is_visible():
        menu.press("Enter")
        expect(menu).to_have_attribute("aria-expanded", "true")
        first = page.locator("#sidebar a").first
        expect(first).to_be_focused()
        page.locator("#sidebar a:visible").last.press("Tab")
        expect(menu).to_have_attribute("aria-expanded", "false")
        expect(page.locator("#sidebar")).to_be_hidden()
        page.wait_for_function("JSON.parse(document.querySelector('#menu').dataset.gpuiState).expanded === false")
        menu.click()
        expect(first).to_be_focused()
        page.keyboard.press("/")
        expect(page.locator("#finder input")).to_be_focused()
        expect(menu).to_have_attribute("aria-expanded", "false")
        page.keyboard.press("Escape")
        expect(menu).to_be_focused()
        menu.click()
        page.locator("#theme").click()
        expect(menu).to_have_attribute("aria-expanded", "false")
        page.locator("#theme").click()
    search.focus()
    page.keyboard.press("/")
    dialog = page.get_by_role("dialog")
    field = dialog.locator("input")
    expect(field).to_be_focused()
    assert page.evaluate("""() => {
        const read = () => [document.documentElement.dataset.theme, localStorage.getItem("gk-docs-theme")];
        const before = read();
        document.getElementById("theme").click();
        return JSON.stringify(read()) === JSON.stringify(before);
    }"""), "Theme changed behind search"
    field.fill("no-such-match")
    expect(dialog.get_by_role("status")).to_have_text("No matching components")
    page.keyboard.press("Enter")
    expect(field).to_be_focused()
    field.fill("  WoRkSpace  ")
    visible = dialog.locator("nav a:visible")
    assert visible.count() >= 2
    expect(visible.first).to_have_attribute("href", "settings.html")
    identity = visible.first.get_attribute("data-gpui-id")
    page.keyboard.press("ArrowDown")
    expect(visible.first).to_be_focused()
    page.keyboard.press("ArrowDown")
    expect(visible.nth(1)).to_be_focused()
    page.keyboard.press("ArrowUp")
    expect(visible.first).to_be_focused()
    page.keyboard.press("ArrowUp")
    expect(field).to_be_focused()
    page.keyboard.press("ArrowUp")
    expect(visible.last).to_be_focused()
    page.keyboard.press("ArrowDown")
    expect(field).to_be_focused()
    field.fill("task")
    target = dialog.locator('a[href$="tasks.html"]')
    expect(target).to_be_visible()
    expect(dialog.locator('a[href$="projects.html"]')).to_be_hidden()
    field.press("Escape")
    expect(dialog).to_be_hidden()
    expect(search).to_be_focused()
    page.wait_for_function("""() => {
        const el = document.querySelector("#finder input");
        return !el.value && JSON.parse(el.dataset.gpuiState).filled === false;
    }""")
    expect(page.locator('#finder a[href="settings.html"]')).to_have_attribute("data-gpui-id", identity)
    page.keyboard.press("Enter")
    expect(dialog.locator("nav a:visible")).to_have_count(len(GROUPS))
    field.fill("task")
    page.keyboard.press("Enter")
    page.wait_for_url("**/tasks.html")
    board = page.locator("#preview .gk-tasks")
    board.locator('[data-gpui-action="add"]').first.click()
    title = board.locator(".gk-task-editor input")
    expect(title).to_be_focused()
    page.keyboard.press("/")
    expect(title).to_have_value("/")
    expect(dialog).to_be_hidden()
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
    if slug == "tasks":
        move = component.locator('[data-gpui-id="sprint:move:t1"]')
        move.focus()
        move.evaluate("""el => {
            window.taskBlurs = 0;
            el.addEventListener("blur", () => window.taskBlurs++);
        }""")
        for key, status in (("ArrowDown", "doing"), ("ArrowDown", "done"),
                            ("ArrowUp", "doing"), ("ArrowUp", "todo")):
            page.keyboard.press(key)
            expect(move).to_have_value(status)
            expect(move).to_be_focused()
            expect(move).to_be_in_viewport()
            if page.evaluate("typeof Element.prototype.moveBefore === 'function'"):
                assert page.evaluate("window.taskBlurs") == 0
    elif slug == "rating":
        radios = component.get_by_role("radio")
        avg = component.locator('[data-gpui-part="average"]')
        expect(avg).to_have_text("4.32")
        expect(radios.nth(3)).to_be_checked()
        radios.nth(3).press("ArrowRight")
        expect(radios.nth(4)).to_be_checked()
        expect(avg).to_have_text("4.36")
        expect(component.locator("meter").first).to_have_attribute("value", "16")
        expect(component.locator(".gk-filled")).to_have_count(5)
        page.locator("#theme").click()
        radios.first.click()
        expect(avg).to_have_text("4.20")
        expect(avg).to_have_attribute("data-gpui-state", '{"score":4.2,"total":25}')
        component.get_by_role("button", name="Reset").click()
        expect(avg).to_have_text("4.32")
        expect(radios.nth(3)).to_be_checked()
        expect(component.locator("meter").first).to_have_attribute("value", "15")
        page.locator("#theme").click()
    elif slug == "range-slider":
        low = component.get_by_role("slider", name="Minimum")
        high = component.get_by_role("slider", name="Maximum")
        matches = component.locator('[data-gpui-part="matches"]')
        expect(matches).to_have_text("141 stays in range")
        low.press("End")
        expect(low).to_have_attribute("aria-valuetext", "$240 per night")
        expect(matches).to_have_text("5 stays in range")
        low.press("ArrowLeft")
        high.press("Home")
        expect(matches).to_have_text("No stays in range")
        expect(matches).to_have_attribute("data-gpui-state", '{"total":0}')
        component.get_by_role("button", name="Reset").click()
        expect(matches).to_have_text("141 stays in range")
        expect(low).to_have_attribute("aria-valuetext", "$100 per night")
        expect(component.locator(".included")).to_have_count(15)
    elif slug == "combobox":
        field = component.get_by_role("combobox")
        assert field.evaluate("(el, label) => el.value === label", "Lisbon")
        for city in ("Porto", "Vienna"):
            field.fill(city.lower())
            expect(component.get_by_role("option")).to_have_count(1)
            check_width(page)
            field.press("ArrowDown")
            expect(field).to_be_focused()
            field.press("Enter")
            assert field.evaluate("(el, label) => el.value === label", city)
            expect(field).to_have_attribute("aria-expanded", "false")
            page.locator("#theme").click()
    elif slug == "split-layout":
        divider = component.locator('[role="separator"]')
        if component.evaluate("el => el.clientWidth >= 42 * parseFloat(getComputedStyle(document.documentElement).fontSize)"):
            expect(divider).to_be_visible()
            divider.press("Shift+ArrowRight")
            expect(divider).to_have_attribute("aria-valuenow", "49")
            divider.dblclick()
            expect(divider).to_have_attribute("aria-valuenow", "44")
        else:
            expect(divider).to_be_hidden()
        component.get_by_role("button", name="Next tip").click()
        expect(component.locator("output")).to_contain_text("keyboard")
    elif slug == "otp-input":
        field = component.locator('input[data-gpui-part="input"]')
        expect(field).to_have_attribute("type", "password")
        assert field.evaluate("el => el.required")
        identity = field.get_attribute("data-gpui-id")
        assert identity
        submit = preview.locator('[data-gpui-id="sample-code-check"]')
        result = preview.locator("output")
        original = page.url
        field.fill("314")
        submit.click()
        expect(field).to_be_focused()
        expect(result).to_be_empty()
        expect(field).to_have_attribute("aria-invalid", "true")
        expect(field).to_have_attribute("data-gpui-error", "malformed")
        check_width(page)
        page.locator("#theme").click()
        field.fill("314159")
        expect(field).to_be_focused()
        expect(field).to_have_value("314159")
        field.press("Enter")
        expect(result).to_have_text("Format correct. Nothing was sent.")
        expect(page).to_have_url(original)
        field.press("Backspace")
        expect(result).to_be_empty()
        field.press("9")
        submit.click()
        expect(result).to_have_text("Format correct. Nothing was sent.")
        expect(field).not_to_have_attribute("aria-invalid", "true")
        expect(field).to_have_attribute("data-gpui-id", identity)
        assert json.loads(component.get_attribute("data-gpui-state"))["complete"]
        assert component.evaluate("""root => [root, ...root.querySelectorAll('*')].every(el =>
            !JSON.stringify(el.dataset).includes('314159'))""")
        check_width(page)
        component.locator('[data-gpui-action="reset"]').press("Enter")
        expect(field).to_be_focused()
        expect(field).to_have_value("")
        expect(result).to_be_empty()
        assert not json.loads(component.get_attribute("data-gpui-state"))["complete"]
        page.locator("#theme").click()
    if slug == "directory":
        sort = component.locator('[data-gpui-part="sort-role"]')
        rows = component.locator('[data-gpui-part="select-row"]')
        for order in ("ascending", "descending"):
            sort.press("Enter")
            expect(sort).to_be_focused()
            header = component.locator('th:has([data-gpui-part="sort-role"])')
            expect(header).to_have_attribute("aria-sort", order)
            expect(rows).to_have_count(6)
            check_width(page)
            page.locator("#theme").click()
        component.locator('[data-gpui-part="next"]').press("Enter")
        component.locator('[data-gpui-part="next"]').press("Enter")
        expect(rows).to_have_count(3)
    if slug == "inbox":
        def action(name):
            return component.locator(f'[data-gpui-action="{name}"]')

        action("next").press("Space")
        expect(action("prev")).to_be_focused()
        expect(component).to_contain_text("Meeting notes")
        action("unread").click()
        action("mark-all").press("Space")
        expect(component.locator(".gk-inbox-empty")).to_be_visible()
        state = component.evaluate("el => JSON.parse(el.dataset.gpuiState)")
        assert state["phase"] == "ready" and state["unread"] == state["page"] == 0, state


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
        scripts = page.evaluate("""() => performance.getEntriesByType('resource')
            .map(r => r.name).filter(s => new URL(s).pathname.endsWith('.js'))""")
        assert not any('/src/' in urlsplit(s).path for s in scripts)
        runtime = [urlsplit(s) for s in scripts if '/modules/' in urlsplit(s).path]
        want = {name for name in GROUPS.get(path.stem, []) if name.endswith(".js")} | {"agent.js"}
        assert sorted(Path(r.path).name for r in runtime) == sorted(want), (path, scripts)
        for r in runtime:
            data = (site / 'modules' / Path(r.path).name).read_bytes()
            assert r.query == 'v=' + hashlib.sha256(data).hexdigest()[:24], r
        check_links(page, base, site)
        controls = page.locator("a,button,input").evaluate_all("""els => els
            .filter(el => !el.closest("#preview"))
            .map(el => [el.dataset.gpuiId, el.dataset.gpuiActions, el.hasAttribute("download")])""")
        ids = [record[0] for record in controls]
        assert len(set(ids)) == len(ids), (path, ids)
        for key, actions, download in controls:
            assert key and key.startswith("docs-") and key.replace("-", "").isalnum(), key
            if download:
                assert json.loads(actions) == ["download"], (key, actions)
        if path.stem in GROUPS:
            current = page.locator('#finder a[aria-current="page"]')
            expect(current).to_have_attribute("href", path.name)
            assert json.loads(current.get_attribute("data-gpui-state"))["current"] == "page"
            check_detail(page, path.stem)
        check_width(page)
        assert not errors, (width, page.url, errors)
    context.close()
    print(f"UI kit docs passed at {width}px with {len(GROUPS)} live previews")


def check_rating_touch(browser, url):
    page = browser.new_page(viewport={"width":320, "height":700}, is_mobile=True, has_touch=True)
    try:
        page.goto(url)
        choices = page.get_by_role("radio")
        expect(choices).to_have_count(5)
        for index in (4, 0, 1, 3, 2):
            radio = choices.nth(index)
            radio.tap()
            expect(radio).to_be_checked()
            expect(page.locator(".gk-filled")).to_have_count(index + 1)
            assert radio.bounding_box()["height"] >= 44
        page.emulate_media(forced_colors="active")
        choices.nth(2).press("ArrowLeft")
        expect(choices.nth(1)).to_be_checked()
        assert choices.nth(1).evaluate("""el => {
            const style = getComputedStyle(el.parentElement);
            return style.outlineStyle !== "none" && parseFloat(style.borderTopWidth) >= 2;
        }""")
    finally:
        page.close()


def run(site):
    assert PREVIEWS.keys() == GROUPS.keys()
    for slug in ("index", *GROUPS):
        markup = (site / (slug + ".html")).read_text()
        assert '<link rel="describedby" type="application/json" href="src/registry.json">' in markup, slug
        assert 'id="agents"' in markup, slug
    hashes = verify()
    source = site / "src"
    data = json.loads((source / "registry.json").read_text())
    assert data["groups"] == GROUPS
    assert data["agents"] == agent_registry(GROUPS)
    assert set(data["files"]) == {*PUBLIC, "README.md", "package.json"}
    for name, digest in data["files"].items():
        actual = hashlib.sha256((source / name).read_bytes()).hexdigest()
        assert actual == digest == hashes[name], name
    for slug, files in {**GROUPS, "source": [*data["files"], "registry.json", "SHA256SUMS"]}.items():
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
                check_rating_touch(browser, f"http://127.0.0.1:{server.server_port}/example/ui/rating.html")
                check_history(browser, f"http://127.0.0.1:{server.server_port}/example/ui/")
                browser.close()
            finally:
                server.shutdown()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--site", type=Path, default=ROOT / "_site/ui")
    run(parser.parse_args().site)
