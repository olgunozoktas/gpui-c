"""Exercise live search updates and delayed index responses in the generated docs."""
import argparse
from http.server import ThreadingHTTPServer
from pathlib import Path
import shutil
import threading
from uuid import uuid4

from playwright.sync_api import expect, sync_playwright
from serve_static import make_handler


def visibility(page, expanded):
    search = page.locator("#site-search")
    expect(page.locator("#search-results")).to_be_visible(visible=expanded)
    expect(search).to_have_attribute("aria-controls", "search-results")
    assert search.evaluate("""(el, expanded) => {
        const state = JSON.parse(el.dataset.gpuiState);
        return state.expanded === expanded && state.filled === !!el.value && state.disabled === false &&
            Object.keys(state).length === 3 &&
            el.dataset.gpuiId === "docs-search" && el.dataset.gpuiAction === "set";
    }""", expanded), "Stale search metadata"


def updates(page, url):
    page.goto(url)
    search = page.locator("#site-search")
    hits = page.locator("#search-results a")
    visibility(page, False)
    search.fill("data table")
    expect(hits.first).to_have_attribute("data-gpui-id", "search-hit-data-table")
    expect(hits.first).to_have_attribute("data-gpui-action", "navigate")
    visibility(page, True)
    # Cover normalized spellings and a different term with the same ordered hits.
    page.evaluate("""() => {
        window.originalHits = [...document.querySelectorAll("#search-results a")];
        window.resultWrites = 0;
        const observer = new MutationObserver(records => { resultWrites += records.length; });
        for (const id of ["search-results", "search-status"])
            observer.observe(document.getElementById(id), {
                subtree:true, childList:true, characterData:true, attributes:true
            });
    }""")
    for query in ("DATA_TABLE", "data-table", "DataTable", " data  table "):
        search.fill(query)
        visibility(page, True)
        assert page.evaluate("""() => {
            const hits = document.querySelectorAll("#search-results a");
            return !resultWrites && hits.length === originalHits.length &&
                originalHits.every((link, i) => link === hits[i]);
        }"""), "Unchanged results were rewritten"

    # Inspect in the same task, before any mutation observer can initialize the links.
    assert search.evaluate("""input => {
        input.value = "a";
        input.dispatchEvent(new Event("input", {bubbles:true}));
        const links = document.querySelectorAll("#search-results a");
        return JSON.parse(input.dataset.gpuiState).expanded && links.length === 10 &&
            Array.from(links).every(el => el.dataset.gpuiId && el.dataset.gpuiAction === "navigate" &&
                JSON.parse(el.dataset.gpuiState).disabled === false);
    }""")
    expect(hits).to_have_count(10)
    search.press("ArrowDown")
    expect(hits.first).to_be_focused()
    for key, hit in (("End", hits.last), ("Home", hits.first)):
        page.keyboard.press(key)
        expect(hit).to_be_focused()
        expect(hit).to_be_in_viewport()
        visibility(page, True)
    # A scroll must reset on a different hit list. Identical aliases keep position.
    page.keyboard.press("End")
    page.keyboard.press("ArrowDown")
    expect(search).to_be_focused()
    page.wait_for_function("() => document.querySelector('#search-results').scrollTop > 0")
    search.fill("A")
    assert page.locator("#search-results").evaluate("el => el.scrollTop > 0")
    search.fill("e")
    expect(hits).to_have_count(10)
    assert page.locator("#search-results").evaluate("el => el.scrollTop === 0")
    search.fill("a")
    search.press("ArrowDown")
    stale = hits.first.element_handle()
    page.keyboard.press("Escape")
    expect(search).to_be_focused()
    expect(search).to_have_value("a")
    visibility(page, False)
    assert stale.evaluate("""el => !el.isConnected &&
        !el.dispatchEvent(new MouseEvent("click", {bubbles:true, cancelable:true}))""")
    search.click()
    visibility(page, True)
    search.press("Escape")
    visibility(page, False)
    search.press("ArrowUp")
    expect(hits.last).to_be_focused()
    visibility(page, True)
    page.keyboard.press("Escape")
    token = uuid4().hex
    search.fill(token)
    expect(page.locator("#search-status")).to_have_text("No matches")
    visibility(page, True)
    assert search.evaluate("""field => !location.href.includes(field.value) &&
        ![field.parentElement, ...field.parentElement.querySelectorAll("*")].some(el =>
            Array.from(el.attributes).some(attr => attr.value.includes(field.value)))"""), "Query leaked"
    search.fill("")
    visibility(page, False)
    search.fill("button")
    visibility(page, True)
    search.evaluate("el => el.disabled = true")
    expect(page.locator("#search-results")).to_be_hidden()
    assert search.evaluate("""el => {
        const state = JSON.parse(el.dataset.gpuiState);
        return state.disabled && !state.expanded && state.filled;
    }""")
    search.evaluate("el => el.disabled = false")
    search.click()
    visibility(page, True)
    page.locator("#theme-toggle").click()
    visibility(page, False)


def delayed(page, url, fail):
    # Hold the browser request until the user has typed or dismissed the results.
    pending = []
    page.route("**/assets/search-index.json*", lambda route: pending.append(route))
    page.add_init_script("""
        const read = Response.prototype.json;
        Response.prototype.json = async function(...args) {
            const rows = await read.apply(this, args);
            if (this.url.includes("/assets/search-index.json"))
                requestAnimationFrame(() => { document.documentElement.dataset.indexRead = "yes"; });
            return rows;
        };
    """)
    page.goto(url)
    search = page.locator("#site-search")
    with page.expect_request("**/assets/search-index.json*"):
        search.fill("button")
    expect(page.locator("#search-status")).to_contain_text("Loading")
    visibility(page, True)
    search.press("Enter")
    expect(page.locator("#search-status")).to_contain_text("Press Enter")
    expect(page).to_have_url(url)
    if fail:
        pending[0].fulfill(status=503, body="")
        expect(page.locator("#search-status")).to_contain_text("unavailable")
        visibility(page, True)
        with page.expect_request("**/assets/search-index.json*"):
            search.fill("data-table")
        expect(page.locator("#search-status")).to_contain_text("Loading")
        pending[1].continue_()
        expect(page.locator("#search-results a").first).to_have_attribute("data-gpui-id", "search-hit-data-table")
        visibility(page, True)
        expect(page).to_have_url(url)
        assert len(pending) == 2
    else:
        search.press("Escape")
        visibility(page, False)
        pending[0].continue_()
        expect(page.locator("html")).to_have_attribute("data-index-read", "yes")
        visibility(page, False)
        expect(search).to_be_focused()
        search.press("ArrowDown")
        first = page.locator("#search-results a").first
        expect(first).to_be_focused()
        expect(first).to_have_attribute("data-gpui-id", "search-hit-button")
        visibility(page, True)
        assert len(pending) == 1


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--site-dir", type=Path, default=Path(__file__).resolve().parents[1] / "_site")
    site = parser.parse_args().site_dir

    class Handler(make_handler(str(site), "/gpui-c/")):
        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            browser = p.chromium.launch(executable_path=shutil.which("chromium"))
            base = f"http://127.0.0.1:{server.server_port}/gpui-c/"
            for width, path, fail in [(1360, "platforms/android/", None), (390, "ui-kit/", None),
                                     (390, "platforms/android/", False), (1360, "platforms/android/", True)]:
                page = browser.new_page(viewport={"width": width, "height": 850})
                page.set_default_timeout(6000)
                errors = []
                page.on("pageerror", lambda error: errors.append(str(error)))
                if fail is None:
                    updates(page, base + path)
                else:
                    delayed(page, base + path, fail)
                assert not errors, errors
                page.close()
            browser.close()
        finally:
            server.shutdown()
    print("Search updates, keyboard navigation, dismissal and retry passed")
