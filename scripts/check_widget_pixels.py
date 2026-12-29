#!/usr/bin/env python3
"""Check 3:1 contrast on idle WASM gallery controls after building _site."""
import json
import shutil
import threading
from functools import partial
from http.server import ThreadingHTTPServer

from playwright.sync_api import sync_playwright

from check_theme_web import _luminance
from test_component_previews import Handler, ROOT


def samples(page, url, variant, widget):
    page.goto(f"{url}/components/{widget}/?variant={variant}")
    role = "progressbar" if widget == "progress" else widget
    selector = f'[data-gpui-mirror][role="{role}"]'
    if widget == "switch":
        selector += '[aria-checked="false"]'
    control = page.locator(selector)
    control.wait_for(state="attached")
    for mode in ("dark", "light"):
        if mode == "light":
            page.click("#theme-toggle")
        result = control.evaluate("""(el, dark) => {
            const {instance, runtime} = window.__gpuiDocs;
            if (instance.stepNow(performance.now()) < 0 || instance.getProp("dark") !== dark)
                throw Error("Failed to render requested theme");
            const {id, role, bounds} = instance.inspect(el.dataset.gpuiId);
            const ctx = document.querySelector("#gpui-demo-canvas").getContext("2d");
            function pixel(dx) {
                const x = Math.floor(bounds.x + dx), y = Math.floor(bounds.y + bounds.h / 2);
                const [r, g, b, a] = ctx.getImageData(x, y, 1, 1).data;
                if (a !== 255) throw Error("Expected opaque widget interior");
                return [r, g, b];
            }
            // The 40px off switch has a 16px thumb inset 3px. The gallery
            // bars start at 64%, safely between the two sample points.
            const [left, right] = role === "switch" ? [11, 29] : [bounds.w / 4, 3 * bounds.w / 4];
            return {id, variant: runtime.meta.variant, foreground: pixel(left), track: pixel(right)};
        }""", mode == "dark")
        low, high = sorted(_luminance(result[key]) for key in ("foreground", "track"))
        yield dict(widget=widget, mode=mode, requested=variant,
                   contrast=(high + 0.05) / (low + 0.05), **result)


def main():
    handler = partial(Handler, directory=str(ROOT / "_site"))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{server.server_port}"
        browser = p.chromium.launch(executable_path=shutil.which("chromium"))
        page = browser.new_page(reduced_motion="reduce")
        rows = [row for variant in ("scalar", "auto")
                for widget in ("slider", "progress", "switch")
                for row in samples(page, url, variant, widget)]
        browser.close()
        server.shutdown()
    print(json.dumps(rows, indent=2))
    for scalar, simd in zip(rows[:6], rows[6:], strict=True):
        if scalar["variant"] != "scalar" or simd["variant"] != "simd128":
            raise SystemExit("Expected scalar and SIMD128 WASM builds")
        for key in ("id", "widget", "mode", "foreground", "track"):
            if scalar[key] != simd[key]:
                raise SystemExit(f"WASM widget {key} differs across variants")
    if any(row["contrast"] < 3 for row in rows):
        raise SystemExit("WASM widget contrast below 3:1")


if __name__ == "__main__":
    main()
