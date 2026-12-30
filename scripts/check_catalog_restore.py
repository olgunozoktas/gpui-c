"""Real input, visibility, lazy loading and visual shifts on native guide filters."""
import json
import shutil
import sys
import threading
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import expect, sync_playwright

from test_platform_guides import Handler, SITE


def cls(events):
    best = total = 0
    start = prev = -10000
    for t, value, recent in events:
        if recent:
            continue
        if t - prev >= 1000 or t - start >= 5000:
            start, total = t, 0
        prev = t
        total += value
        best = max(best, total)
    return best


def check(browser, url, width):
    page = browser.new_page(viewport=dict(width=width, height=900), reduced_motion="reduce")
    page.add_init_script("""
      window.shifts = [];
      window.collect = entries => entries.forEach(e =>
        shifts.push([e.startTime, e.value, e.hadRecentInput]));
      window.observer = new PerformanceObserver(list => collect(list.getEntries()));
      observer.observe({type:"layout-shift", buffered:true});
    """)
    requests = []
    page.on("request", lambda req: requests.append(req.url) if "/previews/" in req.url else None)
    page.goto(url + "platforms/linux/#components", wait_until="networkidle")
    root = page.locator("#components")
    buttons = root.locator("[data-native-source-filter]")
    native = root.locator("[data-native-source-filter=native]")
    link = root.locator("[data-native-id=button]")
    assert page.evaluate("window.find('Compare four button styles')")
    page.evaluate("getSelection().removeAllRanges()")
    before = len(requests)
    interaction_start = page.evaluate("performance.now()")
    native.click()
    expect(native).to_be_focused()
    page.wait_for_timeout(600)
    assert len(requests) == before, requests[before:]
    assert not page.evaluate("window.find('Compare four button styles')")
    assert link.evaluate("""async a => {
      const {inspectControl} = await import("../../ui-kit/agent.js");
      a.focus();
      return document.activeElement !== a &&
        inspectControl(document, a, a.dataset.gpuiId, "navigate") === null;
    }""")
    expect(root.get_by_role("link")).to_have_count(3)
    page.keyboard.press("Tab")
    expect(root.locator("[data-native-source=native]").first).to_be_focused()
    page.keyboard.press("Shift+Tab")
    expect(native).to_be_focused()
    buttons.first.click()
    expect(buttons.first).to_be_focused()
    expect(root.get_by_role("link")).to_have_count(23)
    page.wait_for_timeout(650)
    events = page.evaluate("() => { collect(observer.takeRecords()); return shifts; }")
    assert page.evaluate("window.find('Compare four button styles')")
    geometry = root.evaluate("""root => {
      const input = root.querySelector("#native-filter");
      return ["", "gpui", "field", "workspace", "none", "button", "data-table", "x11", "vulkan"].map(q => {
        input.value = q;
        input.dispatchEvent(new Event("input"));
        const top = root.getBoundingClientRect().top;
        const headings = [...root.querySelectorAll(":scope > section:not([hidden]) h3")];
        return [q, root.offsetHeight, ...headings.map(h => Math.round(h.getBoundingClientRect().top - top))];
      });
    }""")
    page.close()
    return dict(width=width, initial_requests=before, total_requests=len(requests),
                events=events, cls=cls(events), geometry=geometry, interaction_start=interaction_start,
                interaction_cls=cls([e for e in events if e[0] >= interaction_start]))


if __name__ == "__main__":
    handler = partial(Handler, directory=str(Path(sys.argv[1]) if len(sys.argv) > 1 else SITE))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = p.chromium.launch(executable_path=shutil.which("chromium"))
        base = f"http://127.0.0.1:{server.server_port}/"
        print(json.dumps([check(browser, base, w) for w in (320, 390, 1360)]))
        browser.close()
        server.shutdown()
