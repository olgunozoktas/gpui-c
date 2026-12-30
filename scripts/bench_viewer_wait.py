"""Compare modal and predecoded thumbnail decode waits with separate task probes."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import shutil

from playwright.sync_api import sync_playwright

from bench_native_viewer import VIEWPORT, run_trial, serve
from viewer_report import INPUTS, SHARED, schedule


TRIAL = """async (trigger, {probe, first}) => {
    const source = document.querySelector('[data-native-id="button"] img');
    const dialog = document.querySelector("#native-viewer");
    const channel = probe ? new MessageChannel() : null;
    const result = [];
    const timeout = new Promise((_, reject) => setTimeout(() => reject(Error("Viewer timeout")), 30000));
    async function cycle(kind) {
        const start = performance.now();
        trigger.click();
        const image = dialog.querySelector('img');
        const rect = image.getBoundingClientRect();
        const target = kind === "viewer" ? image : source;
        const layout = performance.now();
        let task;
        if (channel) {
            task = new Promise(resolve => {
                channel.port1.onmessage = () => resolve(performance.now() - layout);
                channel.port2.postMessage(0);
            });
        }
        await target.decode();
        const end = performance.now();
        const row = {kind, layout:layout-start, wait:end-layout};
        if (channel) row.task = await task;
        // Match the modal lifecycle without timing its decode in control cycles.
        if (target === source) await image.decode();
        if (rect.width !== 760 || rect.height !== 320 || image.naturalWidth !== 760 ||
            image.naturalHeight !== 320 || image.currentSrc !== source.currentSrc ||
            !dialog.matches(":modal") || !dialog.contains(document.activeElement) ||
            dialog.dataset.nativeCurrent !== "button" ||
            dialog.dataset.gpuiTheme !== document.documentElement.dataset.theme)
            throw Error("Viewer state mismatch");
        const closed = new Promise(resolve => dialog.addEventListener("close", resolve, {once:true}));
        dialog.querySelector("[data-viewer-close]").click();
        await closed;
        if (document.activeElement !== trigger || dialog.open || dialog.querySelector("img") ||
            dialog.hasAttribute("data-native-current") || dialog.hasAttribute("data-gpui-theme"))
            throw Error("Viewer cleanup mismatch");
        for (const key of ["layout", "wait", "task"]) {
            if (key in row) row[key] = +row[key].toFixed(3);
        }
        result.push(row);
    }
    for (let i = 0; i < 22; i++) {
        const kind = i % 2 === first ? "viewer" : "thumbnail";
        await Promise.race([cycle(kind), timeout]);
    }
    if (channel) {
        channel.port1.close();
        channel.port2.close();
    }
    return result;
}"""


def fingerprint(arm, site):
    expected = {**INPUTS[arm], **SHARED}
    for name, digest in expected.items():
        if sha256((site / name).read_bytes()).hexdigest() != digest:
            raise ValueError(f"Unexpected fixture {arm} {name}")
    return expected


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    args = parser.parse_args()
    sites = dict(A=args.baseline, B=args.candidate)
    hashes = {arm: fingerprint(arm, site) for arm, site in sites.items()}
    rows = []
    versions = set()
    with serve(args.baseline) as a, serve(args.candidate) as b, sync_playwright() as pw:
        servers = dict(A=a, B=b)
        for probe in (False, True):
            for session in range(4):
                browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
                versions.add(browser.version)
                for index, theme, order in schedule(4):
                    if index != session:
                        continue
                    for arm in order:
                        origin, pngs = servers[arm]
                        cycles = run_trial(browser, origin, theme, pngs, TRIAL,
                                           dict(probe=probe, first=session // 2))
                        rows.append(dict(session=session, probe=probe, arm=arm, theme=theme,
                                         additional_png_gets=0, cycles=cycles))
                browser.close()
    if len(versions) != 1:
        raise ValueError("Browser changed")
    for arm, site in sites.items():
        fingerprint(arm, site)
    print(json.dumps(dict(chromium=versions.pop(), viewport=VIEWPORT, sha256=hashes,
                          contexts=rows), separators=(",", ":"), allow_nan=False))


if __name__ == "__main__":
    main()
