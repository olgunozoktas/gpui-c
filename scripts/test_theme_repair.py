"""Repair stale theme controls on persisted pageshow without changing the preference."""
import argparse
from http.server import ThreadingHTTPServer
from pathlib import Path
import shutil
import threading

from playwright.sync_api import expect, sync_playwright

from serve_static import make_handler


def probe(browser, base, reference, standalone):
    page = browser.new_page(viewport={"width": 390, "height": 800})
    errors, failures = [], []
    page.on("pageerror", lambda error: errors.append(str(error)))
    route = "ui/account.html" if reference else "index.html"
    button = page.locator("#theme" if reference else "#theme-toggle")
    if standalone:
        module = "ui/docs.js" if reference else "assets/docs-app.js"
        page.route("**/" + module + "*", lambda request: request.abort())
    try:
        page.goto(base + route)
        expect(button).to_be_visible()
        page.evaluate("""() => {
            window.themeEvents = 0;
            window.addEventListener("gpui-theme", () => ++window.themeEvents);
        }""")
        for changes, mode in enumerate(("light", "dark"), 1):
            button.click()
            expect(page.locator("html")).to_have_attribute("data-theme", mode)
            for disabled in (True, False):
                # Let any generic agent observer settle before simulating stale saved markup.
                button.evaluate("(el, value) => { el.disabled = value; }", disabled)
                actual = button.evaluate("""(el, mode) => {
                    const opposite = mode === "dark" ? "light" : "dark";
                    const reference = el.id === "theme";
                    el.dataset.gpuiTheme = opposite;
                    el.dataset.gpuiState = JSON.stringify({disabled:!el.disabled});
                    if (reference) {
                        el.setAttribute("aria-pressed", String(opposite === "dark"));
                        document.getElementById("preview").dataset.mode = opposite;
                    } else {
                        el.textContent = mode === "dark" ? "Dark" : "Light";
                    }
                    window.dispatchEvent(new PageTransitionEvent("pageshow", {persisted:true}));
                    return {
                        root:document.documentElement.dataset.theme, mode:el.dataset.gpuiTheme,
                        state:JSON.parse(el.dataset.gpuiState), disabled:el.disabled,
                        label:reference ? el.getAttribute("aria-label") : el.innerText,
                        pressed:el.getAttribute("aria-pressed"),
                        preview:document.getElementById("preview")?.dataset.mode ?? null
                    };
                }""", mode)
                if disabled:
                    button.evaluate("el => el.click()")
                assert page.evaluate("window.themeEvents") == changes, "Unexpected theme event on repair"
                assert page.evaluate("localStorage.getItem('gk-docs-theme')") == mode
                expected = {
                    "root": mode, "mode": mode, "state": {"disabled": disabled},
                    "disabled": disabled, "label": "Dark" if mode == "light" else "Light",
                    "pressed": None, "preview": None,
                }
                if reference:
                    expected.update(label="Toggle theme", pressed=str(mode == "dark").lower(), preview=mode)
                    expected["state"]["pressed"] = mode == "dark"
                if actual != expected:
                    diff = {k: (expected[k], actual[k]) for k in expected if actual[k] != expected[k]}
                    failures.append((route, standalone, mode, disabled, diff))
        assert not errors, errors
        return failures
    finally:
        page.close()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--site-dir", type=Path, default=Path(__file__).resolve().parents[1] / "_site")
    parser.add_argument("--browser", choices=("chromium", "firefox", "webkit"), default="chromium")
    args = parser.parse_args()

    class Handler(make_handler(str(args.site_dir), "/gpui-c/")):
        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            executable = shutil.which("chromium") if args.browser == "chromium" else None
            browser = getattr(p, args.browser).launch(executable_path=executable)
            base = f"http://127.0.0.1:{server.server_port}/gpui-c/"
            failures = []
            for standalone in (False, True):
                for reference in (False, True):
                    failures.extend(probe(browser, base, reference, standalone))
            browser.close()
            assert not failures, failures
        finally:
            server.shutdown()
    print("Theme control repair passed with and without application modules")
