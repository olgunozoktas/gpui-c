"""Stagger the hero, preview controller and docs module on a real fragment visit."""
from functools import partial
from hashlib import sha256
from http.server import ThreadingHTTPServer
import json
from pathlib import Path
import shutil
import sys
import threading
import time
from urllib.parse import urlsplit

from playwright.sync_api import sync_playwright

from check_catalog_restore import cls
from test_platform_guides import Handler


OBSERVE = """window.moves = [];
window.capture = rows => rows.forEach(e => moves.push([e.startTime, e.value, e.hadRecentInput,
  e.sources.map(s => [s.node?.closest?.('[data-gpui-id]')?.dataset.gpuiId ||
    s.node?.className || s.node?.nodeName, s.previousRect.y, s.currentRect.y])]));
window.observer = new PerformanceObserver(list => capture(list.getEntries()));
observer.observe({type:"layout-shift", buffered:true});
"""
SNAP = """async () => {
  await document.fonts.ready;
  await new Promise(done => requestAnimationFrame(() => requestAnimationFrame(done)));
  const boxes = ['.native-hero img', '#components', '#components header',
                 '.native-card', '.native-grid img'].map(sel => {
    const r = document.querySelector(sel).getBoundingClientRect();
    return [Math.round(r.y+scrollY), Math.round(r.height)];
  });
  return {boxes, scroll:scrollY, target:Math.round(document.querySelector('#components')
    .getBoundingClientRect().top - document.querySelector('.topbar').getBoundingClientRect().bottom)};
}"""


def run(browser, site, check):
    hero, controller = threading.Event(), threading.Event()

    class Stagger(Handler):
        def do_GET(self):
            path = urlsplit(self.path).path
            if path.endswith("catalog.css"):
                time.sleep(.08)
            elif path.endswith("previews.js"):
                if not controller.wait(20):
                    return self.send_error(504)
            elif path.endswith(".png") and "/previews/" not in path:
                if not hero.wait(20):
                    return self.send_error(504)
            elif path.endswith("docs-app.js"):
                time.sleep(.12)
            super().do_GET()

        def end_headers(self):
            if not urlsplit(self.path).path.endswith("/"):
                self.send_header("Cache-Control", "public, max-age=300")
            super().end_headers()

    rows = []
    with ThreadingHTTPServer(("127.0.0.1", 0), partial(Stagger, directory=str(site))) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            for host, width in (("linux", 320), ("linux", 1360), ("ios", 390), ("android", 320),
                                ("macos", 1360), ("windows", 390)):
                for theme in ("light", "dark"):
                    motion = "reduce" if theme == "light" else "no-preference"
                    with browser.new_context(viewport=dict(width=width, height=900), reduced_motion=motion) as ctx:
                        ctx.add_init_script(OBSERVE + f"localStorage.setItem('gk-docs-theme','{theme}');")
                        for warm in (False, True):
                            page = ctx.new_page()
                            if not warm:
                                hero.clear()
                                controller.clear()
                            page.goto(f"http://127.0.0.1:{server.server_port}/platforms/{host}/#components",
                                      wait_until="commit")
                            stages = []
                            if not warm:
                                page.locator(".site-footer").wait_for(state="attached")
                                stages.append(page.evaluate(SNAP))
                                hero.set()
                                page.locator(".native-hero img").evaluate("img=>img.decode()")
                                stages.append(page.evaluate(SNAP))
                                assert page.locator("#components header").is_hidden()
                                controller.set()
                            page.wait_for_load_state("load")
                            page.locator("#native-filter").wait_for()
                            stages.append(page.evaluate(SNAP))
                            events, sources, cached = page.evaluate("""() => {
                              capture(observer.takeRecords());
                              const src = [...document.querySelectorAll('#components img')];
                              const resources = performance.getEntriesByType('resource');
                              return [moves, src.every(img => img.getAttribute("src") ===
                                img.dataset[document.documentElement.dataset.theme]),
                                resources.some(r => r.name.includes('/previews.js') &&
                                  !r.transferSize && r.decodedBodySize > 0)];
                            }""")
                            assert sources and page.locator("html").get_attribute("data-theme") == theme
                            assert cached == warm, (host, warm, cached)
                            if check:
                                assert all(s["boxes"] == stages[-1]["boxes"] for s in stages), (host, stages)
                                assert abs(stages[-1]["target"] - 18) <= 1, (host, stages)
                            rows.append(dict(host=host, width=width, theme=theme, motion=motion,
                                             cached=cached, stages=stages, events=events, cls=cls([e[:3] for e in events])))
                            page.close()
                    print(site.name, host, width, file=sys.stderr, flush=True)
        finally:
            hero.set()
            controller.set()
            server.shutdown()
    return dict(samples=rows, hashes={p:sha256((site / p).read_bytes()).hexdigest()
                                     for p in ("platforms/catalog.css", "platforms/previews.js",
                                               "assets/docs-app.js", "assets/styles.css")})


if __name__ == "__main__":
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        print(json.dumps(dict(chromium=browser.version, baseline=run(browser, Path(sys.argv[1]), False),
                              candidate=run(browser, Path(sys.argv[2]), True))))
        browser.close()
