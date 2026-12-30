"""Interleave two published Linux guides, with a fresh browser context per arm."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import platform
import shutil

from playwright.sync_api import sync_playwright

from bench_native_viewer import VIEWPORT, measure, serve
from viewer_report import schedule


def fingerprints(site):
    return {name: sha256((site / name).read_bytes()).hexdigest() for name in (
        "platforms/linux/index.html", "platforms/catalog.css", "platforms/previews.js",
        "assets/docs-app.js", "assets/theme.js", "assets/styles.css", "platforms/previews/button.png", "platforms/previews/light/button.png")}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--rounds", type=int, default=12)
    parser.add_argument("--repeats", type=int, default=10)
    args = parser.parse_args()
    if args.repeats < 1:
        parser.error("Need at least one repeat")
    plan = list(schedule(args.rounds))
    sites = {"A": args.baseline, "B": args.candidate}
    hashes = {arm: fingerprints(site) for arm, site in sites.items()}
    for name, digest in hashes["A"].items():
        if name.endswith(".png") and digest != hashes["B"][name]:
            parser.error("Use identical source images")
    rows = []
    with serve(args.baseline) as a, serve(args.candidate) as b, sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        servers = {"A": a, "B": b}
        for index, theme, order in plan:
            row = dict(round=index, theme=theme, order=order)
            for arm in order:
                origin, pngs = servers[arm]
                row[arm] = measure(browser, origin, theme, args.repeats, pngs)
            rows.append(row)
        browser.close()
    if hashes != {arm: fingerprints(site) for arm, site in sites.items()}:
        raise ValueError("Inputs changed during run")
    print(json.dumps(dict(chromium=browser.version, host=platform.platform(), viewport=VIEWPORT,
                          rounds=args.rounds, repeats=args.repeats, sha256=hashes, pairs=rows),
                     separators=(",", ":"), allow_nan=False))


if __name__ == "__main__":
    main()
