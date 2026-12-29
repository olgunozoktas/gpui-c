"""Measure dialog activation, focus restoration and repeated open/cancel cycles in Chromium."""
import argparse
import json
import math
import shutil
import statistics
import threading
from functools import partial
from pathlib import Path
from http.server import ThreadingHTTPServer

from playwright.sync_api import sync_playwright

from bench_tab_keys import Handler, SITE


WORKLOAD = """async ({warmup, samples, bursts, cyclesPerBurst}) => {
    const {instance: api, runtime} = window.__gpuiDocs;
    const check = (ok, why) => { if (!ok) throw Error(why); };
    const frame = () => new Promise(resolve => requestAnimationFrame(resolve));
    const step = () => api.stepNow(performance.now());
    await frame();
    await frame();
    check(crossOriginIsolated && api.sceneId === 108, "setup");
    // Accept either catalog default. Begin timing with the opener available.
    if (api.getProp("open")) {
        check(api.activate("1032"), "initial cancel");
        const rc = step();
        check(rc === 1 || rc === 3, "initial refresh");
        await frame();
    }
    check(!api.getProp("open") && api.inspect("1030"), "missing opener");

    const metrics = {openActivate: [], openStepNow: [], cancelActivate: [], cancelStepNow: [], burst: []};
    const followUpPaints = {open: 0, cancel: 0, burst: 0};
    let idleChecks = 0, idlePaints = 0;
    const onFrame = api.onFrame;
    function verify(open) {
        const id = open ? "1032" : "1030";
        check(api.getProp("open") === open, "incorrect open property");
        check(document.activeElement?.dataset.gpuiId === id, "expected DOM focus on " + id);
        check(api.inspect(id)?.state.focused, "expected painted focus on " + id);
    }
    function transition(open, record) {
        const id = open ? "1030" : "1032";
        const start = performance.now();
        const accepted = api.activate(id);
        const dispatched = performance.now();
        const rc = step();
        const refreshed = performance.now();
        check(accepted && (rc === 1 || rc === 3), "expected changed frame after " + id);
        verify(open);
        if (record) {
            (open ? metrics.openActivate : metrics.cancelActivate).push((dispatched - start) * 1000);
            (open ? metrics.openStepNow : metrics.cancelStepNow).push((refreshed - dispatched) * 1000);
        }
        return refreshed - start;
    }
    async function drain(mode, open) {
        api.onFrame = info => {
            if (info.rendered) followUpPaints[mode]++;
            onFrame.call(api, info);
        };
        await frame();
        api.onFrame = info => {
            idleChecks++;
            if (info.rendered) idlePaints++;
            onFrame.call(api, info);
        };
        const rc = step();
        api.onFrame = onFrame;
        check(rc === 0 && idlePaints === 0, "unexpected idle paint after " + mode);
        verify(open);
    }
    for (let i = 0; i < warmup + samples; ++i) {
        transition(true, i >= warmup);
        await drain("open", true);
        transition(false, i >= warmup);
        await drain("cancel", false);
    }
    // Sum synchronous activation + refresh time, excluding correctness probes.
    for (let i = 0; i < bursts; ++i) {
        let elapsed = 0;
        for (let j = 0; j < cyclesPerBurst; ++j) {
            elapsed += transition(true, false);
            elapsed += transition(false, false);
        }
        metrics.burst.push(elapsed * 1000);
        await drain("burst", false);
    }
    return {variant: runtime.meta.variant, metrics, idleChecks, idlePaints, followUpPaints};
}"""


def measure(browser, url, width, variant, workload):
    page = browser.new_page(viewport={"width": width, "height": 900}, reduced_motion="reduce")
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.goto(f"{url}/components/dialog/?variant={variant}")
    assert not page.locator(".inspector").evaluate("el => el.open")
    page.wait_for_function("() => window.__gpuiDocs?.instance")
    result = page.evaluate(WORKLOAD, workload)
    page.close()
    if errors or result["variant"] != ("simd128" if variant == "auto" else "scalar"):
        raise RuntimeError((errors, result["variant"]))
    for name, values in result["metrics"].items():
        result["metrics"][name] = dict(median=statistics.median(values),
                                       p95=sorted(values)[math.ceil(.95 * len(values)) - 1],
                                       samples=values)
    return dict(width=width, height=900, requested=variant, **result)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--site", type=Path, default=SITE)
    args = parser.parse_args()
    workload = dict(warmup=16, samples=96, bursts=24, cyclesPerBurst=4)
    with ThreadingHTTPServer(("127.0.0.1", 0), partial(Handler, directory=str(args.site))) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{server.server_port}"
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        runs = [measure(browser, url, width, variant, workload)
                for width, variant in ((1360, "auto"), (390, "scalar"))]
        print(json.dumps(dict(chromium=browser.version, scene=108, unit="microseconds per operation",
                              workload=workload, runs=runs), indent=2))
        browser.close()
        server.shutdown()
