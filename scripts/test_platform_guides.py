"""Exercise the generated native platform guides in Chromium."""
import hashlib
import json
import re
import shutil
import threading
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlsplit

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
        [link.getAttribute("href"), !!link.querySelector('img[loading="lazy"]'), link.dataset.nativeSource]
    ]))""")
    for component in COMPONENTS:
        href, preview, source = rows[component["id"]]
        assert source == ("wasm" if component["browser_capable"] else "native"), (page.url, component["id"])
        fragment = "#field-" + urlsplit(page.url).path.rstrip("/").split("/")[-1] if component["id"] == "field" else ""
        assert href == "../../" + component["route"] + fragment, (page.url, href)
        if component["browser_capable"]:
            assert preview, (page.url, component["id"])
    ids = section.locator("#native-filter, [data-native-source-filter], a[data-native-id]").evaluate_all(
        "els => els.map(el => el.dataset.gpuiAction && el.dataset.gpuiId)")
    assert all(ids) and len(ids) == len(set(ids)), (page.url, ids)

    visible = section.locator("a[data-native-id]:visible")
    filters = {key: section.locator(f'button[data-native-source-filter="{key}"]')
               for key in ("all", "wasm", "native")}
    expect(section.locator("[data-native-source-filter]")).to_have_count(len(filters))
    for button in filters.values():
        expect(button).to_be_visible()
        expect(button).to_have_accessible_name(re.compile(r"\S"))

    def check_source(selected):
        for key, button in filters.items():
            pressed = key == selected
            expect(button).to_have_attribute("aria-pressed", str(pressed).lower())
            assert json.loads(button.get_attribute("data-gpui-state"))["pressed"] is pressed, (page.url, key)

    def check_results(expected):
        expect(visible).to_have_count(len(expected))
        assert set(visible.evaluate_all("els => els.map(el => el.dataset.nativeId)")) == expected

    check_source("all")
    check_results(set(rows))
    category = "Native-Only Facilities"
    for query, expected in (
        ("gpui_kit_button", {"button"}),
        ("DataTable", {"data-table"}),
        (category, {item["id"] for item in COMPONENTS if item["category"] == category}),
    ):
        field.fill(query)
        check_results(expected)
    field.fill("missing-component-89452")
    expect(visible).to_have_count(0)
    status = section.get_by_role("status")
    expect(status).to_be_visible()
    expect(status).to_contain_text(re.compile(r"\b(no|0)\b", re.I))
    field.clear()
    expect(visible).to_have_count(len(COMPONENTS))
    expect(field).to_be_focused()

    filters["native"].press("Enter")
    expect(filters["native"]).to_be_focused()
    check_source("native")
    check_results({item["id"] for item in COMPONENTS if not item["browser_capable"]})
    field.fill("DataTable")
    check_results(set())
    expect(status).to_be_visible()
    expect(status).to_contain_text(re.compile(r"\b(no|0)\b", re.I))
    filters["wasm"].press("Space")
    expect(filters["wasm"]).to_be_focused()
    expect(field).to_have_value("DataTable")
    check_source("wasm")
    check_results({"data-table"})
    field.clear()
    check_results({item["id"] for item in COMPONENTS if item["browser_capable"]})
    filters["all"].click()
    check_source("all")
    check_results(set(rows))


def check_gallery_sources(page, base, theme):
    # Check the browser's decoded selection, including cards hidden by the filter.
    previews = page.locator("#components a[data-native-id] img")
    loaded = previews.evaluate_all("""images => images.map(img => [
        img.closest('a').dataset.nativeId, img.currentSrc, img.naturalWidth, img.naturalHeight
    ])""")
    expected = {item["id"] for item in COMPONENTS if item["browser_capable"]}
    assert sorted(row[0] for row in loaded) == sorted(expected), (page.url, theme)
    for key, url, width, height in loaded:
        path = ("light/" if theme == "light" else "") + key + ".png"
        source = (SITE.parent / "docs/previews" / path).read_bytes()
        version = hashlib.sha256(source).hexdigest()[:24]
        assert url == f"{base}platforms/previews/{path}?v={version}", (page.url, theme, key, url)
        assert (SITE / "platforms/previews" / path).read_bytes() == source, path
        assert (width, height) == (760, 320), (url, width, height)


def check_account_previews(section, route, platform, theme):
    frames = {"phone": "iPhone", "tablet": "iPad"} if platform == "ios" else {
        key: key for key in ("email", "password", "errors")
    }
    expect(section.locator("img")).to_have_count(len(frames))
    decoded = set()
    for key, stem in frames.items():
        link = section.locator(f'a[data-gpui-id="{platform}-preview-{key}"]')
        expect(link).to_have_attribute("data-gpui-action", "navigate")
        expect(link).to_have_accessible_name(re.compile(r"\S"))
        expect(link).to_have_attribute("data-gpui-theme", theme)
        filename = f"{stem}-{theme}.png"
        source = (SITE.parent / "docs" / platform / filename).read_bytes()
        assert (SITE / route / filename).read_bytes() == source, filename
        target = link.get_attribute("href")
        prefix = filename + "?v="
        version = target.removeprefix(prefix)
        assert target.startswith(prefix) and len(version) >= 12, target
        assert hashlib.sha256(source).hexdigest().startswith(version), target
        img = link.locator("img")
        expect(img).to_be_visible()
        expect(img).to_have_attribute("src", target)
        assert link.evaluate("a => a.href === a.querySelector('img').currentSrc"), target
        summary = img.evaluate("""async img => {
            const canvas = document.createElement('canvas');
            canvas.width = img.naturalWidth;
            canvas.height = img.naturalHeight;
            const ctx = canvas.getContext('2d');
            ctx.drawImage(img, 0, 0);
            const rgba = ctx.getImageData(0, 0, canvas.width, canvas.height).data;
            const levels = new Set();
            for (let i = 0; i < rgba.length; i += 4) levels.add(rgba[i]);
            const digest = await crypto.subtle.digest('SHA-256', rgba);
            return [canvas.width, canvas.height, rgba[0], levels.size, [...new Uint8Array(digest)]];
        }""")
        w, h, corner, levels, digest = summary
        if platform in ("linux", "windows"):
            assert (w, h) == (390, 640), (filename, w, h)
        else:
            assert (320 <= w < 600 if key == "phone" else 600 <= w <= 1400)
        assert w < h and levels > 32 and (corner < 128) == (theme == "dark"), (filename, summary)
        assert [int(img.get_attribute(attr)) for attr in ("width", "height")] == [w, h]
        assert bytes(digest) not in decoded, filename
        decoded.add(bytes(digest))


def walk_previews(page):
    page.locator("#components [data-native-zoom]").first.click()
    dialog = page.locator("#native-viewer")
    dialog.evaluate("""async viewer => {
        const image = viewer.querySelector("img");
        const links = Array.from(document.querySelectorAll("#components a[data-native-id]"))
            .filter(link => link.querySelector("img"));
        for (const link of links) {
            await image.decode();
            if (viewer.dataset.nativeCurrent !== link.dataset.nativeId ||
                viewer.dataset.gpuiTheme !== link.dataset.gpuiTheme ||
                image.currentSrc !== link.querySelector("img").src ||
                viewer.querySelector("a").href !== link.href ||
                image.naturalWidth !== 760 || image.naturalHeight !== 320)
                throw Error("Incorrect preview for " + link.dataset.nativeId);
            viewer.querySelector("[data-viewer-next]").click();
        }
    }""")
    page.mouse.click(1, 1)
    expect(dialog).to_be_hidden()
    expect(page.locator("#components [data-native-zoom]").first).to_be_focused()


def check_viewer(page, field):
    dialog = page.locator("#native-viewer")
    triggers = page.locator("#components [data-native-zoom]:visible")
    expect(triggers).to_have_count(1)
    trigger = triggers.first
    trigger.press("Enter")
    expect(dialog).to_have_attribute("data-native-current", "data-table")
    expect(dialog.locator("[data-viewer-next]")).to_be_disabled()
    expect(dialog.locator("[data-viewer-prev]")).to_be_disabled()
    size = dialog.locator("[data-viewer-size]")
    if page.viewport_size["width"] < 800:
        size.click()
        expect(size).to_have_attribute("aria-pressed", "true")
        assert dialog.locator(".viewer-frame").evaluate("el => el.scrollLeft > 0")
    else:
        expect(size).to_be_hidden()
    assert dialog.locator("img").evaluate("img => img.offsetWidth") == 760
    assert dialog.evaluate("el => el.scrollWidth <= el.clientWidth && el.offsetWidth <= innerWidth")
    page.keyboard.press("Escape")
    expect(trigger).to_be_focused()
    expect(field).to_have_value("DataTable")
    field.clear()
    expect(triggers).to_have_count(sum(item["browser_capable"] for item in COMPONENTS))
    assert triggers.evaluate_all("els => els.every(el => el.dataset.gpuiActions && el.dataset.gpuiId)")
    field.fill("Workspace")
    keys = triggers.evaluate_all("els => els.map(el => el.dataset.nativeZoom)")
    assert 1 < len(keys) < 20
    trigger.click()
    expect(size).to_have_attribute("aria-pressed", "false")
    page.keyboard.press("ArrowLeft")
    expect(dialog).to_have_attribute("data-native-current", keys[-1])
    page.keyboard.press("ArrowRight")
    for key in keys:
        expect(dialog).to_have_attribute("data-native-current", key)
        card = page.locator(f'[data-native-id="{key}"]')
        expect(dialog.locator("img")).to_have_attribute("src", card.locator("img").get_attribute("src"))
        assert dialog.locator("a").evaluate("a => a.href") == card.evaluate("a => a.href")
        dialog.locator("[data-viewer-next]").click()
    expect(dialog).to_have_attribute("data-native-current", keys[0])
    dialog.locator("[data-viewer-close]").click()
    expect(trigger).to_be_focused()
    expect(dialog.locator("img")).to_have_count(0)
    field.clear()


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
    section = page.locator(f'#account[data-gpui-scope="{name.lower()}-account"]')
    if name == "Windows":
        filename = "account-gdi.json"
        result = section.locator('a[data-gpui-id="windows-gdi-result"]')
        expect(result).to_be_visible()
        expect(result).to_have_attribute("href", filename)
        report = page.request.get(base + route + filename)
        assert report.ok and report.body() == (SITE.parent / "reports/benchmarks" / filename).read_bytes()
    if name == "Linux":
        proof = section.locator('[data-gpui-id="linux-account-parity"]')
        expect(proof).to_have_attribute("data-result", "passed")
        expect(proof.locator("dd")).to_have_text(["6 of 6", "1,497,600", "0"])
        filename = "account-wayland-parity.json"
        expect(proof.locator("a")).to_have_attribute("href", filename)
        result = page.request.get(base + route + filename)
        assert result.ok and result.body() == (SITE.parent / "reports/benchmarks" / filename).read_bytes()
        expect(section.locator("tbody tr")).to_have_count(2)
        report = page.request.get(base + route + "account-x11.json")
        assert report.ok and report.body() == (SITE.parent / "reports/benchmarks/account-x11.json").read_bytes()
        expect(section.locator('[data-gpui-id="linux-x11-timings"]')).to_have_attribute("href", "account-x11.json")
    if name == "iOS":
        expect(section).to_contain_text("8301–8303")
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
    field = page.locator("#native-filter")
    visible = page.locator("#components a[data-native-id]:visible")
    nodes = "#components, #native-filter, #components a[data-native-id], #components img"
    original = page.evaluate_handle("selector => Array.from(document.querySelectorAll(selector))", nodes)
    for theme in ("dark", "light", "dark"):
        field.fill("DataTable")
        if page.locator("html").get_attribute("data-theme") != theme:
            page.locator("#theme-toggle").click()
        expect(page.locator("html")).to_have_attribute("data-theme", theme)
        expect(field).to_have_value("DataTable")
        expect(visible).to_have_count(1)
        expect(visible).to_have_attribute("data-native-id", "data-table")
        assert page.locator(nodes).evaluate_all("""(current, original) =>
            current.length === original.length && current.every((node, i) => node === original[i])
        """, original), (page.url, theme)
        images.evaluate_all("""images => Promise.all(images.map(image => {
            image.loading = 'eager';
            return image.decode();
        }))""")
        check_gallery_sources(page, base, theme)
        check_viewer(page, field)
        field.clear()
        expect(visible).to_have_count(len(COMPONENTS))
        if name == "iOS":
            expect(section).to_contain_text("iOS 18.5 Simulator")
        if name in ("iOS", "Linux", "Windows"):
            check_account_previews(section, route, name.lower(), theme)
        page.evaluate("document.fonts.ready")
        assert page.evaluate("document.documentElement.scrollWidth <= innerWidth"), (
            page.url, page.viewport_size, theme
        )

    walk_previews(page)
    original.dispose()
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


def check_copy(browser, base):
    page = browser.new_page()
    page.goto(base + "platforms/linux/")
    build = page.get_by_role("button", name="Copy build commands")
    expect(page.get_by_role("button", name="Copy run commands")).to_be_visible()
    status = page.locator("#platform-build-feedback")
    page.evaluate("""() => {
        window.writes = [];
        Object.defineProperty(navigator, 'clipboard', {value:{
            writeText: () => new Promise((ok, fail) => writes.push({ok, fail}))
        }});
    }""")
    for calls, result in (
        ("b.click(); writes.shift().ok(); await 0; b.click(); writes.shift().ok()", "Copied!"),
        ("b.click(); b.click(); writes.pop().fail(); await 0; writes.shift().ok()", "Copy blocked"),
        ("b.click(); writes.shift().ok()", "Copied!"),
    ):
        build.evaluate("async b => {" + calls + "}")
        expect(build).to_have_text(result)
        expect(status).to_have_text(result)
        expect(build).to_have_text("Copy")
        expect(status).to_be_empty()
    page.close()


def check_startup(browser, base):
    route = base + "platforms/ios/#components"
    with browser.new_context() as context:
        source = context.new_page()
        source.goto(base + "platforms/linux/")
        source.evaluate("localStorage.setItem('gk-docs-theme', 'light')")
        page = context.new_page()
        page.route("**/assets/docs-app.js*", lambda route: route.abort())
        requests = []
        page.on("request", lambda request: requests.append(request.url))
        page.goto(route, wait_until="networkidle")
        search = page.locator("#native-filter")
        search.fill("gpui_kit_button")
        expect(page.locator("[data-native-zoom]:visible")).to_have_count(1)
        expect(page.locator("[data-native-zoom=button]")).to_be_visible()
        search.clear()
        card = page.locator('[data-native-id="button"]')
        expect(card).to_have_attribute("data-gpui-theme", "light")
        page.locator("#components img, #account img").evaluate_all("""images =>
            Promise.all(images.map(img => { img.loading = 'eager'; return img.decode(); }))""")
        check_gallery_sources(page, base, "light")
        assert not any(re.search(r"/previews/[^/]+\.png|-dark\.png", url) for url in requests), requests
        zoom = page.locator('[data-native-zoom="button"]')
        zoom.click()
        viewer = page.locator("#native-viewer")
        expect(viewer).to_have_attribute("data-gpui-theme", "light")
        source.evaluate("localStorage.setItem('gk-docs-theme', 'dark')")
        expect(card).to_have_attribute("data-gpui-theme", "dark")
        expect(viewer).to_have_attribute("data-gpui-theme", "dark")
        expect(viewer.locator("img")).to_have_attribute("src", card.locator("img").get_attribute("src"))
        page.keyboard.press("Escape")
        expect(zoom).to_be_focused()
        expect(page.locator('[data-gpui-id="ios-preview-phone"]')).to_have_attribute(
            "href", re.compile(r"^iPhone-dark\.png\?v="))
        page.locator("#components img").evaluate_all("imgs => Promise.all(imgs.map(img => img.decode()))")
        check_gallery_sources(page, base, "dark")
    with browser.new_context() as context:
        page = context.new_page()
        page.route("**/platforms/previews.js*", lambda route: route.abort())
        page.goto(route)
        expect(page.locator("#components header")).to_have_count(0)
        expect(page.locator("[data-native-zoom]:visible")).to_have_count(0)
        expect(page.locator("#components a[data-native-id]:visible")).to_have_count(len(COMPONENTS))
        for theme in ("dark", "light"):
            if theme == "light":
                page.locator("#theme-toggle").click()
            page.locator("#components img, #account img").evaluate_all("""images =>
                Promise.all(images.map(img => {img.loading = 'eager'; return img.decode();}))""")
            check_gallery_sources(page, base, theme)
            for link in page.locator(".account-views a").all():
                expect(link).to_have_accessible_name(re.compile(r"\S"))
                expect(link).to_have_attribute("data-gpui-action", "navigate")
                expect(link).to_have_attribute("data-gpui-theme", theme)
                assert link.evaluate("a => a.href === a.querySelector('img').currentSrc")
    with browser.new_context(java_script_enabled=False) as context:
        page = context.new_page()
        page.goto(route)
        expect(page.locator("#components img:visible")).to_have_count(
            sum(item["browser_capable"] for item in COMPONENTS))
        expect(page.locator("[data-native-zoom]:visible")).to_have_count(0)
        expect(page.locator("#account img:visible")).to_have_count(2)
        expect(page.locator("#components header")).to_be_hidden()
        for link in page.locator(".account-views a").all():
            expect(link).to_have_accessible_name(re.compile(r"\S"))
        expect(page.locator("#components a[data-native-id]")).to_have_count(len(COMPONENTS))


if __name__ == "__main__":
    handler = partial(Handler, directory=str(SITE))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = p.chromium.launch(executable_path=shutil.which("chromium"))
        check_copy(browser, f"http://127.0.0.1:{server.server_port}/")
        check_startup(browser, f"http://127.0.0.1:{server.server_port}/")
        for width in (320, 390, 1360):
            check(browser, f"http://127.0.0.1:{server.server_port}/", width)
        browser.close()
        server.shutdown()
