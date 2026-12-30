"""Exercise the generated native platform guides in Chromium."""
import json
import re
import shutil
import threading
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import expect, sync_playwright

SITE = Path(__file__).resolve().parents[1] / "_site"
COMPONENTS = json.loads((SITE.parent / "docs/catalog.json").read_text(encoding="utf-8"))["components"]
PLATFORMS = ("Android", "iOS", "macOS", "Windows", "Linux")


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def open_sidebar(page, mobile):
    sidebar = page.locator("#sidebar")
    if mobile:
        menu = page.locator("#menu-toggle")
        expect(sidebar).to_be_hidden()
        menu.press("Enter")
        expect(menu).to_have_attribute("aria-expanded", "true")
        current = sidebar.locator('a[aria-current="page"]')
        expect(current if current.count() else sidebar.locator("a").first).to_be_focused()
    expect(sidebar).to_be_visible()
    return sidebar


def check_components(page):
    section = page.locator("section#components")
    field = section.locator('input#native-filter[type="search"]')
    expect(field).to_be_visible()
    expect(field).to_have_accessible_name(re.compile(r"\S"))
    links = section.locator("a[data-native-id]")
    expect(links).to_have_count(len(COMPONENTS))
    rows = links.evaluate_all("""links => Object.fromEntries(links.map(link => [
        link.dataset.nativeId,
        [link.getAttribute("href"), !!link.querySelector('img[loading="lazy"]')]
    ]))""")
    for component in COMPONENTS:
        href, preview = rows[component["id"]]
        assert href == "../../" + component["route"], (page.url, href)
        if component["browser_capable"]:
            assert preview, (page.url, component["id"])
    ids = section.locator("#native-filter, a[data-native-id]").evaluate_all(
        "els => els.map(el => el.dataset.gpuiAction && el.dataset.gpuiId)")
    assert all(ids) and len(ids) == len(set(ids)), (page.url, ids)

    visible = section.locator("a[data-native-id]:visible")
    expect(visible).to_have_count(len(COMPONENTS))
    category = "Native-Only Facilities"
    for query, expected in (
        ("gpui_kit_button", {"button"}),
        ("DataTable", {"data-table"}),
        (category, {item["id"] for item in COMPONENTS if item["category"] == category}),
    ):
        field.fill(query)
        expect(visible).to_have_count(len(expected))
        assert set(visible.evaluate_all("els => els.map(el => el.dataset.nativeId)")) == expected
    field.fill("missing-component-89452")
    expect(visible).to_have_count(0)
    status = section.get_by_role("status")
    expect(status).to_be_visible()
    expect(status).to_contain_text(re.compile(r"\b(no|0)\b", re.I))
    field.clear()
    expect(visible).to_have_count(len(COMPONENTS))
    expect(field).to_be_focused()


def check_guide(page, base, name, mobile):
    route = f"platforms/{name.lower()}/"
    selector = f'a[href$="{route}"]'
    link = open_sidebar(page, mobile).locator(selector)
    expect(link).to_contain_text(name)
    link.click()
    expect(page).to_have_url(base + route)
    expect(page).to_have_title(re.compile(rf"\b{name}\b"))
    heading = page.locator("main h1")
    expect(heading).to_be_visible()
    expect(heading).to_have_text(re.compile(rf"\b{name}\b"))

    sidebar = open_sidebar(page, mobile)
    expect(sidebar.locator('a[aria-current="page"]')).to_have_count(1)
    expect(sidebar.locator(selector)).to_have_attribute("aria-current", "page")
    if mobile:
        page.keyboard.press("Escape")
        expect(sidebar).to_be_hidden()
        menu = page.locator("#menu-toggle")
        expect(menu).to_have_attribute("aria-expanded", "false")
        expect(menu).to_be_focused()

    check_components(page)
    controls = page.locator(".native-guide [data-copy-target], #account a")
    ids = controls.evaluate_all(
        "els => els.map(el => el.dataset.gpuiAction && el.dataset.gpuiId)")
    assert ids and all(ids) and len(set(ids)) == len(ids), (page.url, ids)
    if name == "iOS":
        section = page.locator('#account[data-gpui-scope="ios-account"]')
        expect(section).to_contain_text("8301–8303")
        expect(section.locator("img")).to_have_count(2)
        for cpu, runtime, phone, tablet in (
            ("arm64", "26.5", "17 Pro", "13-inch (M5)"),
            ("x86_64", "18.5", "16 Pro", "11-inch (M4)"),
        ):
            row = section.locator(f'[data-gpui-id="ios-{cpu}"]')
            expect(row).to_have_attribute("data-result", "passed")
            expect(row).to_contain_text(f"Runtime {runtime}")
            expect(row.locator("li")).to_have_text([f"iPhone {phone}", f"iPad Pro {tablet}"])
        for key, filename, source in (
            ("timing", "account.json", "reports/benchmarks/ios-account.json"),
            ("guide", "account.txt", "ports/ios/README.md"),
        ):
            expect(section.locator(f'[data-gpui-id="ios-{key}"]')).to_have_attribute("href", filename)
            response = page.request.get(base + route + filename)
            assert response.ok and response.body() == (SITE.parent / source).read_bytes()
    images = page.locator("main img")
    expect(images.first).to_be_visible()
    for theme in ("dark", "light"):
        if page.locator("html").get_attribute("data-theme") != theme:
            page.locator("#theme-toggle").click()
        expect(page.locator("html")).to_have_attribute("data-theme", theme)
        images.evaluate_all("""images => Promise.all(images.map(image => {
            image.loading = 'eager';
            return image.decode();
        }))""")
        if name == "iOS":
            source = SITE.parent / "docs/ios"
            expect(section).to_contain_text("iOS 18.5 Simulator")
            for family in ("iPhone", "iPad"):
                key = "phone" if family == "iPhone" else "tablet"
                link = page.locator(f'[data-gpui-id="ios-preview-{key}"]')
                expect(link).to_have_attribute("data-gpui-theme", theme)
                filename = f"{family}-{theme}.png"
                target = link.get_attribute("href")
                assert target.startswith(filename + "?v=")
                img = link.locator("img")
                expect(img).to_have_attribute("src", target)
                assert (SITE / route / filename).read_bytes() == (source / filename).read_bytes()
                summary = img.evaluate("""img => {
                    const canvas = document.createElement('canvas');
                    canvas.width = img.naturalWidth;
                    canvas.height = img.naturalHeight;
                    const ctx = canvas.getContext('2d');
                    ctx.drawImage(img, 0, 0);
                    const rgba = ctx.getImageData(0, 0, canvas.width, canvas.height).data;
                    const levels = new Set();
                    for (let i = 0; i < rgba.length; i += 4) levels.add(rgba[i]);
                    return [canvas.width, canvas.height, rgba[0], levels.size];
                }""")
                w, h, corner, levels = summary
                assert (320 <= w < 600 if family == "iPhone" else 600 <= w <= 1400)
                assert w < h and levels > 32 and (corner < 128) == (theme == "dark"), summary
                assert [int(img.get_attribute(attr)) for attr in ("width", "height")] == [w, h]
        page.evaluate("document.fonts.ready")
        assert page.evaluate("document.documentElement.scrollWidth <= innerWidth"), (
            page.url, page.viewport_size, theme
        )

    search = page.locator("#site-search")
    search.fill(name)
    results = page.locator("#search-results")
    result = results.locator(selector)
    expect(result).to_be_visible()
    assert result.evaluate("link => link.href") == base + route, page.url
    search.press("Escape")
    expect(results).to_be_hidden()
    expect(search).to_be_focused()
    search.clear()
    expect(results.locator("a")).to_have_count(0)


def check_reference(page, base, mobile):
    page.goto(base)
    sidebar = open_sidebar(page, mobile)
    expect(sidebar.locator("details[open]")).to_have_count(0)
    expect(sidebar.locator(".references a:visible")).to_have_count(0)
    groups = sidebar.locator("summary")
    expect(groups).to_have_count(4)
    ids = sidebar.locator("summary, a").evaluate_all("els => els.map(e => e.dataset.gpuiId)")
    assert all(ids) and len(ids) == len(set(ids))
    summary = sidebar.locator('[data-gpui-id="nav-group-engine"]')
    if mobile:
        summary.tap()
    else:
        summary.press("Enter")
    current = sidebar.locator('[data-gpui-id="nav-page-reactive"]')
    expect(current).to_be_visible()
    assert summary.evaluate("el => JSON.parse(el.dataset.gpuiState).expanded")
    current.click()
    expect(page).to_have_url(base + "components/reactive/")
    sidebar = open_sidebar(page, mobile)
    expect(sidebar.locator("details[open]")).to_have_count(1)
    expect(current).to_have_attribute("aria-current", "page")
    expect(current).to_be_in_viewport()
    summary.press("Space")
    expect(current).to_be_hidden()
    assert not summary.evaluate("el => JSON.parse(el.dataset.gpuiState).expanded")
    if mobile:
        page.keyboard.press("Escape")
        open_sidebar(page, mobile)
        page.keyboard.press("Escape")
    page.locator("#site-search").fill("DataTable")
    page.locator('#search-results a[href$="components/data-table/"]').click()
    sidebar = open_sidebar(page, mobile)
    expect(sidebar.locator("details[open]")).to_have_count(1)
    expect(sidebar.locator('[data-gpui-id="nav-page-data-table"]')).to_be_in_viewport()


def check(browser, base, width):
    page = browser.new_page(has_touch=width <= 900, viewport={"width": width, "height": 900}, reduced_motion="reduce")
    page.set_default_timeout(5000)
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.goto(base)
    for name in PLATFORMS:
        check_guide(page, base, name, width <= 900)
        assert not errors, (name, width, errors)
        print(width, name, flush=True)
    page.goto(base + "agent-id/")
    ios = page.locator('[data-gpui-id="agent-ios-account"]')
    expect(ios).to_have_attribute("data-gpui-action", re.compile(r".+"))
    ios.click()
    expect(page).to_have_url(base + "platforms/ios/#account")
    expect(page.locator("#account h2")).to_be_in_viewport()
    page.goto(base + "platforms/design/")
    stage = page.locator(".compare-stage")
    assert stage.locator("img").count() == 2
    for img in stage.locator("img").all():
        assert img.evaluate("async el => { await el.decode(); return [el.naturalWidth, el.naturalHeight] }") == [1152, 720]
    control = page.locator('[data-gpui-id="design-split"]')
    stage.scroll_into_view_if_needed()
    box = stage.bounding_box()
    x, y = box["x"], box["y"] + box["height"] / 2
    if width <= 900:
        page.touchscreen.tap(x + box["width"] * 0.25, y)
    else:
        page.mouse.move(x + box["width"] * 0.5, y)
        page.mouse.down()
        page.mouse.move(x + box["width"] * 0.25, y, steps=4)
        page.mouse.up()
    expect(control).to_have_value("25")
    expect(control).to_be_focused()
    expect(control).to_have_attribute("aria-valuetext", "25% C, 75% RS")
    assert control.evaluate("el => JSON.parse(el.dataset.gpuiState).value") == 25
    for key in ("Home", "End"):
        page.locator("#compare-position").press(key)
        expected = 0 if key == "Home" else stage.evaluate("el => el.clientWidth")
        assert stage.locator("span").evaluate("el => el.offsetLeft") == expected
    assert page.evaluate("document.documentElement.scrollWidth <= window.innerWidth")
    assert not errors, (width, errors)
    check_reference(page, base, width <= 900)
    assert not errors, errors
    page.close()


if __name__ == "__main__":
    handler = partial(Handler, directory=str(SITE))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = p.chromium.launch(executable_path=shutil.which("chromium"))
        for width in (320, 390, 1360):
            check(browser, f"http://127.0.0.1:{server.server_port}/", width)
        browser.close()
        server.shutdown()
