"""Check both account previews with unversioned modules cached from an older site."""
import argparse
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import shutil
import sys
import threading

from playwright.sync_api import sync_playwright

PREFIX = "/gpui-c/"
MODULES = ("ui-kit/account.js", "ui/src/account.js")
ROUTES = ("ui-kit/#account", "ui/account.html")


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        if not self.path.startswith(PREFIX):
            return self.send_error(404)
        # Preserve the query so versioned imports always use the current build.
        relative = self.path[len(PREFIX):]
        self.directory = self.server.previous if relative in MODULES else self.server.site
        self.path = "/" + relative
        super().do_GET()


def probe(page, url):
    page.goto(url)
    form = page.locator(".gk-account")
    email = form.locator('input[type="email"]')
    form.locator('button[type="submit"]').click()

    def state():
        return form.evaluate("""form => Array.from(form.querySelectorAll('input'), input => [
            input.ariaInvalid, JSON.parse(input.dataset.gpuiState).invalid,
            document.getElementById(input.getAttribute('aria-describedby')).textContent
        ])""")

    password = ["true", True, "Enter your password."]
    initial = state()
    email.fill("sample@example.org")
    corrected = state()
    email.fill("malformed")
    regressed = state()
    correct = (
        initial == [["true", True, "Enter your email address."], password]
        and corrected == [["false", False, ""], password]
        and regressed == [["true", True, "Enter a valid email address."], password]
    )
    if not correct:
        print(url, "initial", initial, "corrected", corrected, "regressed", regressed, file=sys.stderr)
    return correct


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--site", type=Path, default=Path(__file__).resolve().parents[1] / "_site")
    parser.add_argument("--previous", type=Path, required=True)
    args = parser.parse_args()
    for module in MODULES:
        if not (args.previous / module).is_file():
            parser.error(f"missing previous module: {args.previous / module}")

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server, sync_playwright() as pw:
        server.site = str(args.site)
        server.previous = str(args.previous)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        base = f"http://127.0.0.1:{server.server_port}{PREFIX}"
        correct = 0
        try:
            for route in ROUTES:
                page = browser.new_page()
                correct += probe(page, base + route)
                page.close()
        finally:
            browser.close()
            server.shutdown()
    print(f"{correct}/{len(ROUTES)} correct account probes")
    return int(correct != len(ROUTES))


if __name__ == "__main__":
    raise SystemExit(main())
