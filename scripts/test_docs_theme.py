"""Exercise theme persistence across generated docs, canvases and the UI Kit."""
import argparse
from http.server import ThreadingHTTPServer
from pathlib import Path
import shutil
import threading

from playwright.sync_api import expect, sync_playwright
from serve_static import make_handler


def check(page, mode):
    expect(page.locator("html")).to_have_attribute("data-theme", mode)
    expect(page.locator("#theme-toggle")).to_have_text("Dark" if mode == "light" else "Light")


def check_control(page, dark):
    page.wait_for_function("""dark => {
      const el = document.querySelector("#ctrl-dark");
      return window.__gpuiDocs?.instance?.getPropI32(1) === Number(dark) &&
        el.checked === dark && JSON.parse(el.dataset.gpuiState || "{}").checked === dark;
    }""", arg=dark, timeout=12000)
    assert page.evaluate("localStorage.getItem('gk-docs-theme')") == "light"


def check_reference(page, mode):
    expect(page.locator("html")).to_have_attribute("data-theme", mode)
    expect(page.locator("#preview")).to_have_attribute("data-mode", mode)
    dark = mode == "dark"
    expect(page.locator("#theme")).to_have_attribute("aria-pressed", str(dark).lower())
    page.wait_for_function("""dark => JSON.parse(document.querySelector("#theme")
        .dataset.gpuiState || "{}").pressed === dark""", arg=dark)


def verify_reconciliation(browser, url):
    context = browser.new_context(viewport={"width": 390, "height": 790})
    page, writer = context.new_page(), context.new_page()
    page.add_init_script("""(() => {
        const write = Storage.prototype.setItem;
        Storage.prototype.setItem = function(key, value) {
            if (this === localStorage && key === "gk-docs-theme")
                throw new DOMException("Full", "QuotaExceededError");
            write.call(this, key, value);
        };
    })()""")
    try:
        writer.goto(url + "api/")
        page.goto(url + "ui/account.html")
        page.locator("#theme").click()
        check_reference(page, "light")
        page.goto(url + "platforms/linux/")
        check(page, "light")
        # No theme listener runs in this tab while the other tab saves dark.
        page.goto("about:blank")
        writer.evaluate("localStorage.setItem('gk-docs-theme', 'dark')")
        page.goto(url + "ui/account.html")
        check_reference(page, "dark")
        assert page.evaluate("sessionStorage.getItem('gk-docs-theme')") is None
        page.locator("#theme").click()
        # A delayed notification for the value already observed must not
        # undo the more recent failed write.
        page.evaluate("""window.dispatchEvent(new StorageEvent('storage', {
            key:'gk-docs-theme', newValue:'dark', storageArea:localStorage
        }))""")
        check_reference(page, "light")
        page.goto(url + "ui-kit/")
        check(page, "light")
        page.locator("#example-alert-dialog button").first.click()
        expect(page.locator("dialog:modal")).to_be_visible()
        page.locator("#theme-toggle").evaluate("button => button.click()")
        check(page, "light")
        page.keyboard.press("Escape")
        page.locator("#theme-toggle").click()
        check(page, "dark")
        page.evaluate("sessionStorage.setItem('gk-docs-theme','light')")
        page.reload()
        check(page, "light")
        # Successful local writes should invalidate a legacy session choice
        # even when removal alone fails.
        writer.evaluate("""() => {
            sessionStorage.setItem("gk-docs-theme", "light");
            Storage.prototype.removeItem = () => { throw Error("blocked"); };
            window.dispatchEvent(new PageTransitionEvent("pageshow", {persisted:true}));
        }""")
        check(writer, "light")
        writer.locator("#theme-toggle").click()
        writer.reload()
        check(writer, "dark")
    finally:
        context.close()


def check_storage_recovery(browser, url):
    page = browser.new_page()
    try:
        page.add_init_script("""(() => {
          const read = Storage.prototype.getItem;
          Storage.prototype.getItem = function(key) {
            if (this === sessionStorage && window.denyReads) throw new DOMException("Blocked");
            return read.call(this, key);
          };
          const write = Storage.prototype.setItem;
          Storage.prototype.setItem = function(key, value) {
            if (key === "gk-docs-theme") throw new DOMException("Blocked");
            return write.call(this, key, value);
          };
        })()""")
        page.goto(url + "api/")
        page.evaluate("window.denyReads = true")
        page.locator("#theme-toggle").click()
        check(page, "light")
        # Recovering access to an empty store provides no newer preference.
        page.evaluate("""() => {
          window.denyReads = false;
          dispatchEvent(new PageTransitionEvent("pageshow", {persisted:true}));
        }""")
        check(page, "light")
    finally:
        page.close()


def verify(browser, url):
    check_storage_recovery(browser, url)
    verify_reconciliation(browser, url)
    context = browser.new_context(viewport={"width": 1360, "height": 850})
    page = context.new_page()
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    reference = context.new_page()
    reference.on("pageerror", lambda e: errors.append(str(e)))
    reference.goto(url + "ui/account.html")
    check_reference(reference, "dark")
    page.goto(url)
    check(page, "dark")
    page.locator("#theme-toggle").click()
    check(page, "light")
    page.locator('a[data-gpui-id="nav-perf"]').click()
    check(page, "light")
    check_reference(reference, "light")
    reference.locator("#theme").click()
    check(page, "dark")
    page.locator("#theme-toggle").click()
    check_reference(reference, "light")
    page.reload()
    check(page, "light")
    page.goto(url + "components/button/")
    check(page, "light")
    check_control(page, False)
    page.locator("#ctrl-dark").check()
    check_control(page, True)
    page.locator("#btn-share-demo").click()
    page.reload()
    check(page, "light")
    check_control(page, True)
    page.locator("#btn-reset-demo").click()
    check_control(page, False)
    page.locator("#ctrl-dark").check()
    page.evaluate("window.previousInstance = window.__gpuiDocs.instance")
    page.locator("#variant-toggle").click()
    page.wait_for_function("() => window.previousInstance !== window.__gpuiDocs.instance", timeout=5000)
    check_control(page, False)
    page.goto(url + "ui-kit/")
    check(page, "light")
    expect(page.locator("#kit-gallery")).to_have_attribute("data-mode", "light")
    page.goto(url + "ui/")
    expect(page.locator("html")).to_have_attribute("data-theme", "light")
    page.locator("#theme").click()
    page.go_back()
    check(page, "dark")
    check_reference(reference, "dark")
    page.goto(url + "ui/rating.html")
    check_reference(page, "dark")
    page.locator("#theme").click()
    page.goto(url + "ui/range-slider.html")
    check_reference(page, "light")
    page.reload()
    check_reference(page, "light")
    page.locator("#theme").click()
    page.go_back()
    check_reference(page, "dark")
    page.go_forward()
    check_reference(page, "dark")
    page.goto(url + "platforms/android/")
    check(page, "dark")
    other = context.new_page()
    other.on("pageerror", lambda e: errors.append(str(e)))
    other.goto(url + "api/")
    other.locator("#theme-toggle").click()
    check(page, "light")
    check_reference(reference, "light")
    reference.evaluate("""() => {
      document.documentElement.dataset.theme = "dark";
      window.dispatchEvent(new PageTransitionEvent("pageshow", {persisted:true}));
    }""")
    check_reference(reference, "light")
    # Storage events have null keys for clear(). Always read the latest value.
    for edit in ("removeItem('gk-docs-theme')", "clear()", "setItem('gk-docs-theme','unknown')"):
        other.evaluate("localStorage." + edit)
        check(page, "dark")
        check_reference(reference, "dark")
        page.locator("#theme-toggle").click()
        check_reference(reference, "light")
    reference.route("**/ui/docs.js*", lambda route: route.abort())
    reference.reload()
    expect(reference.locator("html")).to_have_attribute("data-theme", "light")
    # The saved theme still applies when the main ES module cannot start.
    other.route("**/assets/docs-app.js*", lambda route: route.abort())
    other.reload()
    check(other, "light")
    check_reference(reference, "light")
    reference.locator("#theme").click()
    check(other, "dark")
    check(page, "dark")
    other.locator("#theme-toggle").click()
    check_reference(reference, "light")
    check(page, "light")
    for control in (reference.locator("#theme"), other.locator("#theme-toggle")):
        expect(control).to_have_attribute("data-gpui-theme", "light")
        expect(control).to_have_attribute("data-gpui-action", "activate")
    assert not errors, errors
    context.close()

    for failure in ("blocked", "quota", "both"):
        context = browser.new_context(viewport={"width": 390, "height": 790})
        page = context.new_page()
        page.on("pageerror", lambda e: errors.append(str(e)))
        page.add_init_script("""(() => {
          const failure = '%s';
          const block = name => Object.defineProperty(window, name, {
            get() { throw new DOMException('Storage unavailable', 'SecurityError'); }
          });
          if (failure === 'quota') {
            const write = Storage.prototype.setItem;
            Storage.prototype.setItem = function(key, value) {
              if (this === localStorage && !window.allowWrite)
                throw new DOMException('Storage full', 'QuotaExceededError');
              write.call(this, key, value);
            };
          } else block('localStorage');
          if (failure === 'both') block('sessionStorage');
        })()""" % failure)
        page.goto(url + "ui/account.html")
        check_reference(page, "dark")
        page.locator("#theme").click()
        check_reference(page, "light")
        page.goto(url + "platforms/linux/")
        mode = "dark" if failure == "both" else "light"
        check(page, mode)
        page.reload()
        check(page, mode)
        page.go_back()
        if failure != "both":
            check_reference(page, mode)
        page.go_forward()
        check(page, mode)
        if failure == "quota":
            writer = page.context.new_page()
            writer.goto(url + "api/")
            writer.evaluate("localStorage.setItem('gk-docs-theme','dark')")
            check(page, "dark")
            assert page.evaluate("sessionStorage.getItem('gk-docs-theme')") is None
            writer.close()
            page.locator("#theme-toggle").click()
            page.reload()
            check(page, "light")
            page.evaluate("window.allowWrite = true")
            page.locator("#theme-toggle").click()
            check(page, "dark")
            assert page.evaluate("localStorage.getItem('gk-docs-theme')") == "dark"
            assert page.evaluate("sessionStorage.getItem('gk-docs-theme')") is None
            page.reload()
            check(page, "dark")
        else:
            page.locator("#theme-toggle").click()
            check(page, "light" if failure == "both" else "dark")
        assert not errors, errors
        context.close()


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--browser", choices=("chromium", "firefox", "webkit"), default="chromium")
    parser.add_argument("--site-dir", default=Path(__file__).resolve().parents[1] / "_site")
    args = parser.parse_args()

    class Handler(make_handler(str(args.site_dir), "/gpui-c/")):
        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = getattr(p, args.browser).launch(executable_path=shutil.which("chromium") if args.browser == "chromium" else None)
        print(args.browser, browser.version, flush=True)
        verify(browser, f"http://127.0.0.1:{server.server_port}/gpui-c/")
        browser.close()
        server.shutdown()
        print("Theme persistence and storage fallback passed")
