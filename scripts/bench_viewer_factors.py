"""Isolate desktop grid and pre-open focus in temporary copies of e42dfee."""
from base64 import b64encode
from contextlib import ExitStack
from hashlib import sha384
import json
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory

from playwright.sync_api import sync_playwright

from bench_native_viewer import measure, serve
from bench_viewer_pairs import fingerprints
from viewer_report import INPUTS, SHARED


def pin(data):
    digest = sha384(data).digest()
    return f'?v={digest.hex()[:24]}" integrity="sha384-{b64encode(digest).decode()}"'


def prepare(root, name):
    page = root / "platforms/linux/index.html"
    html = page.read_text()
    for factor, path, line in (
        ("G", "catalog.css", "#native-viewer[open] { display:grid; grid-template-rows:auto minmax(0,1fr) auto; }"),
        ("F", "previews.js", "      button.focus({preventScroll:true});"),
    ):
        if factor in name:
            continue
        asset = root / "platforms" / path
        before = asset.read_bytes()
        if before.count(line.encode()) != 1 or html.count(pin(before)) != 1:
            raise ValueError("Unrecognized viewer fixture")
        after = before.replace(line.encode(), b"")
        asset.write_bytes(after)
        html = html.replace(pin(before), pin(after))
    page.write_text(html)


def main():
    source = Path(sys.argv[1])
    if fingerprints(source) != {**INPUTS["B"], **SHARED}:
        raise ValueError("Expected Pages e42dfee")
    arms = ("GF", "G", "F", "none")
    sessions = []
    hashes = {}
    servers = {}
    with TemporaryDirectory() as work, ExitStack() as stack, sync_playwright() as pw:
        for arm in arms:
            root = Path(work) / arm
            # Restrict the temporary server to the assets of this guide.
            for sub in ("assets", "platforms", "ui-kit", "ui", "wasm"):
                shutil.copytree(source / sub, root / sub)
            prepare(root, arm)
            hashes[arm] = fingerprints(root)
            servers[arm] = stack.enter_context(serve(root))
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        for i in range(8):
            group = {}
            for offset in (0, 1, 3, 2):
                arm = arms[(i + offset) % 4]
                origin, pngs = servers[arm]
                group[arm] = measure(browser, origin, "dark", 10, pngs)
            sessions.append(group)
        browser.close()
    print(json.dumps(dict(chromium=browser.version, theme="dark", sha256=hashes, sessions=sessions),
                     separators=(",", ":")))


if __name__ == "__main__":
    main()
