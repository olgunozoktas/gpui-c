"""Measure synthetic accordion clicks, unchanged writes and eight-action bursts in Chromium."""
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


WORKLOAD = """async ({warmup, samples, batch, bursts, toggles}) => {
    const {instance: api, runtime} = window.__gpuiDocs;
    const check = (ok, why) => { if (!ok) throw Error(why); };
    const frame = () => new Promise(resolve => requestAnimationFrame(resolve));
    const step = () => api.stepNow(performance.now());
    await frame();
    await frame();
    const headers = [...document.querySelectorAll("[data-gpui-mirror][aria-expanded]")];
    const ids = headers.map(el => el.dataset.gpuiId);
    check(crossOriginIsolated && api.sceneId === 107 && ids.join() === "1020,1021", "setup");
    const expanded = [true, false];
    function verify() {
        check(api.getProp("expanded") === expanded[0], "C expanded property");
        headers.forEach((el, i) => {
            check(el.isConnected && api.inspect(ids[i]).state.expanded === expanded[i] &&
                  el.getAttribute("aria-expanded") === String(expanded[i]), "header " + i);
        });
    }
    verify();
    const metrics = {clickDispatch: [], stepNow: [], setExpanded: [], burst: [], forced: []};
    const paints = {burst: 0, forced: 0};
    const followUpPaints = {click: 0, burst: 0, forced: 0};
    let idleChecks = 0, idlePaints = 0;
    const onFrame = api.onFrame;
    function observeIdle(info) {
        idleChecks++;
        if (info.rendered) idlePaints++;
        onFrame.call(api, info);
    }
    for (let i = 0; i < warmup + samples; ++i) {
        const index = i % 2;
        const target = headers[index];
        const click = new MouseEvent("click", {bubbles: true, cancelable: true});
        const start = performance.now();
        target.dispatchEvent(click);
        const dispatched = performance.now();
        const rc = step();
        const refreshed = performance.now();
        check(rc === 1 || rc === 3, "expected changed frame");
        expanded[index] = !expanded[index];
        verify();

        // Drain the click's queued callback before measuring unchanged writes.
        api.onFrame = info => {
            if (info.rendered) followUpPaints.click++;
            onFrame.call(api, info);
        };
        await frame();
        api.onFrame = observeIdle;
        const id = ids[index], value = expanded[index];
        let accepted = 0;
        const before = performance.now();
        for (let j = 0; j < batch; ++j) accepted += api.setExpanded(id, value);
        const after = performance.now();
        check(accepted === batch && step() === 0, "expected unchanged writes");
        await frame();
        api.onFrame = onFrame;
        check(idlePaints === 0, "unexpected idle paint");
        verify();
        if (i >= warmup) {
            metrics.clickDispatch.push((dispatched - start) * 1000);
            metrics.stepNow.push((refreshed - dispatched) * 1000);
            metrics.setExpanded.push((after - before) * 1000 / batch);
        }
    }
    for (let i = 0; i < bursts; ++i) {
        for (const mode of i % 2 ? ["burst", "forced"] : ["forced", "burst"]) {
            api.onFrame = info => {
                if (info.rendered) paints[mode]++;
                onFrame.call(api, info);
            };
            let accepted = 0;
            const start = performance.now();
            for (let j = 0; j < toggles; ++j) {
                accepted += api.activate(ids[j % 2]);
                if (mode === "forced") step();
            }
            if (mode === "burst") step();
            metrics[mode].push((performance.now() - start) * 1000);
            check(accepted === toggles, "activation rejected");
            for (let j = 0; j < toggles; ++j) expanded[j % 2] = !expanded[j % 2];
            verify();
            api.onFrame = info => {
                if (info.rendered) followUpPaints[mode]++;
                onFrame.call(api, info);
            };
            await frame();
            verify();
        }
    }
    api.onFrame = onFrame;
    // The original host can paint a pointer release before the next activation.
    check(paints.forced >= bursts * toggles && paints.burst >= bursts, "unexpected paint counts");
    return {variant: runtime.meta.variant, metrics, idleChecks, idlePaints, paints, followUpPaints};
}"""


def measure(browser, url, width, variant, workload):
    page = browser.new_page(viewport={"width": width, "height": 900}, reduced_motion="reduce")
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.goto(f"{url}/components/accordion/?variant={variant}")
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
    workload = dict(warmup=16, samples=96, batch=128, bursts=24, toggles=8)
    with ThreadingHTTPServer(("127.0.0.1", 0), partial(Handler, directory=str(args.site))) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{server.server_port}"
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        runs = [measure(browser, url, width, variant, workload)
                for width, variant in ((1360, "auto"), (390, "scalar"))]
        print(json.dumps(dict(chromium=browser.version, scene=107, unit="microseconds per operation",
                              workload=workload, runs=runs), indent=2))
        browser.close()
        server.shutdown()
