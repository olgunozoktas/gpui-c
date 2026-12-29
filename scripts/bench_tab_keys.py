"""Measure synthetic keydown dispatch and synchronous scene 106 refresh in Chromium."""
import json
import math
import shutil
import statistics
import threading
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import sync_playwright

SITE = Path(__file__).resolve().parents[1] / "_site"


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def end_headers(self):
        # Use Chromium's higher resolution performance clock on loopback.
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        super().end_headers()


WORKLOAD = """async ({warmup, samples, batch}) => {
    const {instance: api, runtime} = window.__gpuiDocs;
    const tabs = [...document.querySelectorAll('[data-gpui-mirror][role=tab]')];
    const check = (ok, why) => { if (!ok) throw Error(why); };
    check(crossOriginIsolated && api.sceneId === 106 && tabs.length === 4, "setup");
    const frame = () => new Promise(resolve => requestAnimationFrame(resolve));
    const step = () => api.stepNow(performance.now());
    function verify(index) {
        check(api.getProp("tab") === index && document.activeElement === tabs[index], "active tab");
        tabs.forEach((tab, i) => {
            const state = api.inspect(tab.dataset.gpuiId).state;
            const active = i === index;
            check(state.focused === active && state.selected === active &&
                  tab.getAttribute("aria-selected") === String(active) &&
                  tab.tabIndex === (active ? 0 : -1), "tab state " + i);
        });
    }
    check(api.select(tabs[0].dataset.gpuiId), "initial selection");
    await frame();
    await frame();
    verify(0);
    const metrics = {arrowDispatch: [], stepNow: [], ignoredDispatch: []};
    const keydown = (key, ctrlKey = false) =>
        new KeyboardEvent("keydown", {key, ctrlKey, bubbles: true, cancelable: true});
    let index = 0, idleChecks = 0, idlePaints = 0;
    const onFrame = api.onFrame;
    function observeIdle(info) {
        idleChecks++;
        if (info.rendered) idlePaints++;
        onFrame.call(api, info);
    }
    for (let i = 0; i < warmup + samples; ++i) {
        const delta = i % 8 < 4 ? 1 : -1;
        const arrow = keydown(delta > 0 ? "ArrowRight" : "ArrowLeft");
        const target = tabs[index];
        const start = performance.now();
        target.dispatchEvent(arrow);
        const dispatched = performance.now();
        const rc = step();
        const refreshed = performance.now();
        check(arrow.defaultPrevented && rc === 1, "expected one changed frame");
        index = (index + delta + tabs.length) % tabs.length;
        verify(index);

        // Drain the queued animation callback before measuring the next key.
        api.onFrame = observeIdle;
        await frame();
        api.onFrame = onFrame;
        check(idlePaints === 0, "unexpected follow-up paint");
        const ignored = Array.from({length: batch}, () => keydown("ArrowRight", true));
        const current = tabs[index];
        const before = performance.now();
        for (const event of ignored) current.dispatchEvent(event);
        const after = performance.now();
        check(ignored.every(event => !event.defaultPrevented), "shortcut intercepted");
        api.onFrame = observeIdle;
        const idle = step();
        api.onFrame = onFrame;
        check(idle === 0, "expected idle frame");
        verify(index);
        if (i >= warmup) {
            metrics.arrowDispatch.push((dispatched - start) * 1000);
            metrics.stepNow.push((refreshed - dispatched) * 1000);
            metrics.ignoredDispatch.push((after - before) * 1000 / batch);
        }
    }
    const paints = {burst:0, forced:0};
    metrics.burst = [];
    metrics.forced = [];
    for (let i = 0; i < 24; i++) {
        for (const mode of i % 2 ? ["burst", "forced"] : ["forced", "burst"]) {
            api.onFrame = info => {
                if (info.rendered) paints[mode]++;
                onFrame.call(api, info);
            };
            const events = Array.from({length: 8}, () => keydown("ArrowRight"));
            const start = performance.now();
            for (const event of events) {
                document.activeElement.dispatchEvent(event);
                if (mode === "forced") step();
            }
            if (mode === "burst") step();
            metrics[mode].push((performance.now() - start) * 1000);
            check(events.every(event => event.defaultPrevented), "burst lost navigation");
            verify(index);
            await frame();
        }
    }
    check(paints.burst === 24 && paints.forced === 192, "unexpected burst paint count");
    api.onFrame = onFrame;
    return {variant: runtime.meta.variant, metrics, idleChecks, idlePaints, paints};
}"""


def measure(browser, url, width, variant, workload):
    page = browser.new_page(viewport={"width": width, "height": 900}, reduced_motion="reduce")
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.goto(f"{url}/components/tabs/?variant={variant}")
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
    workload = dict(warmup=16, samples=96, batch=128)
    with ThreadingHTTPServer(("127.0.0.1", 0), partial(Handler, directory=str(SITE))) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{server.server_port}"
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        runs = [measure(browser, url, width, variant, workload)
                for width, variant in ((1360, "auto"), (390, "scalar"))]
        print(json.dumps(dict(chromium=browser.version, scene=106, unit="microseconds per operation",
                              workload=workload, runs=runs), indent=2))
        browser.close()
        server.shutdown()
