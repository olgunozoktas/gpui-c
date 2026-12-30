"""Time first-open phases in a temporary instrumented copy of a built site."""
import argparse
import base64
import hashlib
import json
from pathlib import Path
import shutil
from statistics import median
import tempfile

from playwright.sync_api import sync_playwright
from bench_saved_edits import serve, IDS, KEY, VIEWPORT


def instrument(site):
    js = site / "performance/finder.js"
    html = js.with_name("index.html")
    original = js.read_bytes()
    code = original.decode()
    # Delimit handler work by stable call sites. All probes run on the first click only.
    scroll = [line for line in code.splitlines() if "panel.scrollTop = 0;" in line]
    if len(scroll) != 1:
        raise ValueError("Review scroll reset probe")
    for marker, name in [
        ("  current = catalog.has(id)", "dispatch_and_target"),
        ("  const fresh = dirty ?", "selection"),
        ("  dirty = false;", "rows"),
        ('  savedButton.setAttribute("aria-expanded", "true")', "metadata_and_note"),
        ("  panel.hidden = false;", "disclosure"),
        (scroll[0], "unhide"),
    ]:
        if code.count(marker) != 1:
            raise ValueError("Review phase marker " + marker)
        code = code.replace(marker, f'  window.recordSavedPhase("{name}");\n' + marker)
    js.write_text(code)

    def pin(data):
        return base64.b64encode(hashlib.sha384(data).digest()).decode()

    if html.read_text().count(pin(original)) != 1:
        raise ValueError("Expected one finder integrity pin")
    html.write_text(html.read_text().replace(pin(original), pin(js.read_bytes())))
    return hashlib.sha256(original).hexdigest()


TRIAL = """async ids => {
    await document.fonts.ready;
    document.getElementById(ids.at(-1)).scrollIntoView({behavior:"instant"});
    const list = document.getElementById("saved-list");
    const button = document.getElementById("report-saved");
    if (list.children.length || !button.offsetHeight) throw Error("Already open");
    const phases = {};
    let start;
    window.recordSavedPhase = name => {
        const now = performance.now();
        phases[name] = now - start;
        start = now;
    };
    start = performance.now();
    button.click();
    window.recordSavedPhase("scroll_and_return");
    await Promise.resolve();
    window.recordSavedPhase("microtasks");
    void document.body.offsetHeight;
    window.recordSavedPhase("remaining_layout");
    if (!list.offsetHeight || list.children.length !== ids.length ||
        !list.lastElementChild.firstElementChild.hasAttribute("aria-current"))
        throw Error("Invalid list or selection");
    return phases;
}"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("site", type=Path)
    parser.add_argument("--samples", type=int, default=12)
    args = parser.parse_args()
    if args.samples < 1:
        parser.error("Expected at least one sample")
    with tempfile.TemporaryDirectory() as folder, sync_playwright() as pw:
        site = Path(folder) / "site"
        shutil.copytree(args.site, site)
        digest = instrument(site)
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        with serve(site) as url:
            page = browser.new_page(viewport=VIEWPORT, reduced_motion="reduce")
            page.add_init_script(f'localStorage.setItem("{KEY}", JSON.stringify({json.dumps(IDS)}))')
            samples = []
            for i in range(-2, args.samples):
                if i == -2:
                    page.goto(url)
                else:
                    page.reload()
                page.locator("#report-saved").wait_for()
                row = page.evaluate(TRIAL, IDS)
                if i >= 0:
                    samples.append(row)
            css = hashlib.sha256((site / "performance/finder.css").read_bytes()).hexdigest()
            print(json.dumps(dict(chromium=browser.version, finder_sha256=digest, css_sha256=css, ids=IDS,
                scope="Instrumented first click after loading, 2 warmups. Phase medians are not additive.",
                median_ms={k: round(median(s[k] for s in samples), 3) for k in samples[0]},
                samples_ms=samples), indent=2))
        browser.close()


if __name__ == "__main__":
    main()
