"""Measure portable scale module requests during real Chromium navigations."""
import argparse
from hashlib import sha256
from http.server import ThreadingHTTPServer
import json
from pathlib import Path
import shutil
import threading

from playwright.sync_api import sync_playwright
from bench_kit_cache import Handler, PREFIX

MODULES = PREFIX + "ui/modules/"
PINS = {
    "a8bb94a": "f51b662620b9f1f14dafbe56da08b6c8541de907e71f51f3512245a57f838176",
    "39221ea": "ddfc1ed640045122720adbda55f8ea35ac473639f5a4358a653e3cadb14865f3",
}


class Recorder(Handler):
    def do_GET(self):
        if self.path.startswith(MODULES):
            self.server.requests.append(self.path)
        super().do_GET()


def visit(server, page, root, slug, legacy, cached):
    server.root = root
    server.requests = []
    page.goto(f"http://127.0.0.1:{server.server_port}{PREFIX}ui/{slug}.html")
    page.locator("#preview input[data-gpui-id]").first.wait_for(state="attached")
    rows = page.evaluate("""prefix => performance.getEntriesByType("resource")
        .filter(r => new URL(r.name).pathname.startsWith(prefix))
        .map(r => {
          const url = new URL(r.name);
          return [url.pathname + url.search, r.decodedBodySize, r.transferSize];
        })""", MODULES)
    names = ["agent", "scales"] if legacy else ["agent", "scale-base", slug]
    expected = {}
    for name in names:
        content = (root / "ui/modules" / (name + ".js")).read_bytes()
        key = MODULES + name + ".js?v=" + sha256(content).hexdigest()[:24]
        expected[key] = len(content)
    assert len(rows) == len(expected) and {k: n for k, n, _ in rows} == expected, rows
    misses = sorted(expected.keys() - cached)
    assert sorted(server.requests) == misses, (server.requests, misses)
    assert sorted(k for k, _, size in rows if size) == misses, rows
    cached.update(expected)
    page.goto("about:blank")
    return dict(route=slug, requests=misses, bodyBytes=sum(expected[k] for k in misses),
                decodedBytes=sum(expected.values()), transferSize=sum(r[2] for r in rows),
                modules=sorted(rows))


def measure(browser, server, sites, slug, sibling):
    results = {}
    errors = []
    for version, root in sites.items():
        page = browser.new_page()
        page.on("pageerror", lambda exc: errors.append(str(exc)))
        cached = set()
        legacy = version == "a8bb94a"
        group = results[version] = {}
        group["cold"] = visit(server, page, root, slug, legacy, cached)
        group["repeat"] = visit(server, page, root, slug, legacy, cached)
        group["sibling"] = visit(server, page, root, sibling, legacy, cached)
        if version in PINS:
            group["upgrade"] = visit(server, page, sites["current"], slug, False, cached)
        page.close()
    assert not errors, errors
    return results


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("combined", "split", "current"):
        parser.add_argument(key, type=Path)
    args = parser.parse_args()
    sites = dict(zip(PINS, [args.combined, args.split]))
    for version, root in sites.items():
        if sha256((root / "ui/src/registry.json").read_bytes()).hexdigest() != PINS[version]:
            parser.error("Expected site from " + version)
    sites["current"] = args.current
    with ThreadingHTTPServer(("127.0.0.1", 0), Recorder) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        report = dict(chromium=browser.version, cacheSeconds=3600,
                      scope="One fresh context per starting route and build. Cold, repeat, sibling, "
                            "then upgrade original route. Only ui/modules/ scripts. Uncompressed "
                            "body bytes served. Module rows are URL, decoded bytes, transferSize estimate.")
        for a, b in (("rating", "range-slider"), ("range-slider", "rating")):
            report[a] = measure(browser, server, sites, a, b)
        browser.close()
        server.shutdown()
        print(json.dumps(report, indent=2))
