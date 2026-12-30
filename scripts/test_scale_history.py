"""Check portable scale controls after real Back and Forward navigations."""
import argparse
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import shutil
import threading

from playwright.sync_api import expect, sync_playwright


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *_):
        pass


def check_rating(page, allowed):
    snapshot = page.locator('#preview [data-gpui-scope="review"]').evaluate("""root => {
        const radios = [...root.querySelectorAll("input[type=radio]")];
        const state = el => JSON.parse(el.dataset.gpuiState);
        const average = root.querySelector('[data-gpui-part="average"]');
        return {
            native: radios.filter(r => r.checked).map(r => Number(r.value)),
            checked: radios.filter(r => state(r).checked).map(r => Number(r.value)),
            index: state(root.querySelector('[role="radiogroup"]')).index,
            value: state(root).value,
            filled: root.querySelectorAll(".gk-filled").length,
            output: root.querySelector('[data-gpui-part="value"]').value,
            average: average.value, summary: state(average),
            counts: [...root.querySelectorAll("meter")].reverse().map(m => m.value)
        };
    }""")
    assert len(snapshot["native"]) == 1, snapshot
    value = snapshot["native"][0]
    assert value in allowed, snapshot
    counts = [1, 1, 2, 5, 15]
    counts[value - 1] += 1
    score = sum(i * count for i, count in enumerate(counts, 1)) / 25
    assert snapshot == {
        "native": [value], "checked": [value], "index": value - 1, "value": value,
        "filled": value, "output": f"{value} / 5", "average": f"{score:.2f}",
        "summary": {"score": score, "total": 25}, "counts": counts,
    }, snapshot
    return value


def check_range(page, allowed, maximum=240):
    snapshot = page.locator('#preview [data-gpui-scope="nightly"]').evaluate("""root => {
        const inputs = [...root.querySelectorAll("input[type=range]")];
        const state = el => JSON.parse(el.dataset.gpuiState);
        const matches = root.querySelector('[data-gpui-part="matches"]');
        return {
            native: inputs.map(el => el.valueAsNumber),
            values: inputs.map(el => state(el).value),
            group: [state(root).lower, state(root).upper],
            limits: [inputs[1].ariaValueMin, inputs[0].ariaValueMax],
            labels: inputs.map(el => el.ariaValueText),
            output: root.querySelector('[data-gpui-part="value"]').value,
            total: state(matches).total, matches: matches.value,
            included: [...root.querySelectorAll(".gk-price-chart span")].map(el => el.classList.contains("included"))
        };
    }""")
    low, high = snapshot["native"]
    assert low in allowed and high == maximum, snapshot
    counts = [1, 2, 3, 5, 4, 7, 9, 11, 8, 13, 12, 9, 11, 14, 12, 9, 8, 6, 7, 5, 4, 6, 3, 4, 3, 2, 1, 3, 2, 1, 1]
    included = [low <= rate <= high for rate in range(50, 351, 10)]
    total = sum(count for count, active in zip(counts, included) if active)
    assert snapshot == {
        "native": [low, high], "values": [low, high], "group": [low, high],
        "limits": [str(low), str(high)], "labels": [f"${low} per night", f"${high} per night"],
        "output": f"{low} – {high}", "total": total, "matches": f"{total} stays in range",
        "included": included,
    }, snapshot
    return low


def exercise(browser, base, first, second):
    page = browser.new_page(viewport={"width": 1360, "height": 850}, reduced_motion="reduce")
    page.set_default_timeout(5000)
    errors, failures = [], []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.add_init_script("""addEventListener('pageshow', e => {
        if (e.isTrusted) window.restoredLive = e.persisted;
    })""")
    preview = page.locator("#preview")

    def edit(slug):
        if slug == "rating":
            check_rating(page, [4])
            preview.get_by_role("radio").first.click()
            check_rating(page, [1])
        else:
            check_range(page, [100])
            preview.get_by_role("slider", name="Minimum").press("End")
            check_range(page, [240])

    try:
        page.goto(base + first + ".html")
        edit(first)
        page.locator(f'#sidebar a[href="{second}.html"]').click()
        expect(page).to_have_url(base + second + ".html")
        edit(second)
        page.locator("#theme").click()
        expect(preview).to_have_attribute("data-mode", "light")
        for navigate, slug in [(page.go_back, first), (page.go_forward, second)]:
            navigate()
            expect(page).to_have_url(base + slug + ".html")
            expect(preview).to_have_attribute("data-mode", "light")
            expect(page.locator("#theme")).to_have_attribute("aria-pressed", "false")
            expect(page.locator("html")).to_have_attribute("data-theme", "light")
            assert page.locator("#theme").evaluate("el => JSON.parse(el.dataset.gpuiState).pressed === false")
            page.wait_for_function("typeof window.restoredLive === 'boolean'")
            print(slug, navigate.__name__, "persisted", page.evaluate("window.restoredLive"))
            # Let the browser finish persisted form restoration and pending render work.
            page.evaluate("() => new Promise(done => requestAnimationFrame(() => requestAnimationFrame(done)))")
            try:
                if slug == "rating":
                    value = check_rating(page, [1, 4])
                    preview.get_by_role("radio").nth(value - 1).press("ArrowRight")
                    check_rating(page, [value + 1])
                    preview.get_by_role("button", name="Reset").click()
                    expect(preview.locator('[data-gpui-part="average"]')).to_have_text("4.32")
                    check_rating(page, [4])
                else:
                    low = check_range(page, [100, 240])
                    preview.get_by_role("slider", name="Minimum").press("ArrowLeft")
                    check_range(page, [low - 1])
                    preview.get_by_role("slider", name="Maximum").press("End")
                    check_range(page, [low - 1], maximum=350)
                    preview.get_by_role("button", name="Reset").click()
                    expect(preview.get_by_role("slider", name="Minimum")).to_have_value("100")
                    page.evaluate("() => new Promise(done => setTimeout(done, 0))")
                    check_range(page, [100])
            except AssertionError as exc:
                failures.append((navigate.__name__, slug, str(exc)))
        return failures + errors
    finally:
        page.close()


def check_history(browser, base):
    failures = exercise(browser, base, "rating", "range-slider")
    failures.extend(exercise(browser, base, "range-slider", "rating"))
    assert not failures, failures


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--browser", choices=("chromium", "firefox", "webkit"), default="chromium")
    paths = parser.add_mutually_exclusive_group()
    paths.add_argument("--site", type=Path, help="UI Kit reference directory")
    paths.add_argument("--site-dir", type=Path, default=Path(__file__).resolve().parents[1] / "_site")
    args = parser.parse_args()
    handler = partial(Handler, directory=str(args.site or args.site_dir / "ui"))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            browser = getattr(pw, args.browser).launch(executable_path=shutil.which("chromium") if args.browser == "chromium" else None)
            print(args.browser, browser.version, flush=True)
            base = f"http://127.0.0.1:{server.server_port}/"
            check_history(browser, base)
            browser.close()
        finally:
            server.shutdown()
    print("Rating and range history, theme, keyboard and reset checks passed")
