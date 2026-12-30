"""Exercise a real warm Chromium HTTP cache across three locally hosted releases."""
import argparse
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import shutil
import threading
from urllib.parse import urlsplit

from playwright.sync_api import sync_playwright
from test_kit_cache import PREFIX, ROUTES, probe


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def end_headers(self):
        # Only JavaScript is deliberately fresh across the simulated deployment.
        self.send_header("Cache-Control", "public, max-age=3600" if
                         urlsplit(self.path).path.endswith(".js") else "no-store")
        super().end_headers()

    def do_GET(self):
        if not self.path.startswith(PREFIX):
            return self.send_error(404)
        self.path = self.path[len(PREFIX) - 1:]
        self.directory = str(self.server.root)
        super().do_GET()


def visit(browser, server, route, prior, site):
    context = browser.new_context()
    page = context.new_page()
    errors = []
    page.on("pageerror", lambda exc: errors.append(str(exc)))
    url = f"http://127.0.0.1:{server.server_port}{PREFIX}{route}"
    server.root = prior
    page.goto(url)
    page.locator(".gk-account").wait_for()
    page.goto("about:blank")
    server.root = site
    correct = probe(page, url)
    resources = page.evaluate("""() => performance.getEntriesByType('resource')
      .filter(r => new URL(r.name).pathname.endsWith('.js'))
      .map(r => [new URL(r.name).pathname, r.decodedBodySize, r.transferSize === 0])""")
    assert not errors, errors
    assert len([r for r in resources if r[0].endswith("/agent.js")]) == 1
    account, = [r for r in resources if r[0].endswith("/account.js") and
                not r[0].endswith("/ui/account.js")]
    context.close()
    return dict(correct=correct, accountCached=account[2], scripts=len(resources),
                decodedBytes=sum(r[1] for r in resources))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prior", type=Path)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    args = parser.parse_args()
    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        report = dict(chromium=browser.version, cacheSeconds=3600, routes={})
        for route in ROUTES:
            runs = report["routes"][route] = {"before": [], "after": []}
            for i in range(3):
                for key in (("before", "after") if i % 2 == 0 else ("after", "before")):
                    row = visit(browser, server, route, args.prior, getattr(args, key))
                    runs[key].append(row)
                    assert row["accountCached"] == (key == "before"), (route, row)
                    assert row["correct"] == (key == "after"), (route, row)
        browser.close()
        server.shutdown()
        print(json.dumps(report, indent=2))
