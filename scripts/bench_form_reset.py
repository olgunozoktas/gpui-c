"""Compare targeted native reset handling with deferred full-host refresh."""
import json
import math
import shutil
import statistics
import threading
from functools import partial
from http.server import ThreadingHTTPServer

from playwright.sync_api import sync_playwright
from test_ui_kit import Handler, ROOT


def compare(page, siblings):
    fixture = page.evaluate_handle("""async siblings => {
        const {connectControls} = await import('./agent.js');
        const host = document.createElement('section');
        host.hidden = true;
        const form = document.createElement('form');
        host.append(form);
        for (let i = 0; i < 12; i++) form.append(document.createElement('input'));
        for (let i = 0; i < siblings; i++) host.append(document.createElement('input'));
        document.body.append(host);
        const binding = connectControls(host);
        const fields = [...form.elements];
        const ids = fields.map(el => el.dataset.gpuiId);
        const check = filled => fields.every((el,i) => el.dataset.gpuiId === ids[i] &&
            !!el.value === filled && JSON.parse(el.dataset.gpuiState).filled === filled);
        // The reference path replaces only the agent listener. Keep native defaults.
        const reference = e => {
            if (e.target !== form) return;
            e.stopPropagation();
            setTimeout(() => binding.refresh(), 0);
        };
        return {async run(mode) {
            for (const field of fields) field.value = 'synthetic';
            binding.refreshSubtree(form);
            if (!check(true)) throw Error('initial state');
            if (mode === 'full') window.addEventListener('reset', reference, {capture:true, once:true});
            const start = performance.now();
            form.reset();
            const returned = performance.now();
            await new Promise(done => setTimeout(done, 0));
            const end = performance.now();
            if (!check(false)) throw Error('reset state');
            return {dispatchMs:returned-start, throughTaskMs:end-start};
        }, destroy() { binding.destroy(); host.remove(); }};
    }""", siblings)
    samples = {"targeted": [], "full": []}
    try:
        for i in range(-4, 30):
            for mode in (("full", "targeted") if i % 2 else ("targeted", "full")):
                row = fixture.evaluate("(fixture, mode) => fixture.run(mode)", mode)
                if i >= 0:
                    samples[mode].append(row)
    finally:
        fixture.evaluate("fixture => fixture.destroy()")
        fixture.dispose()
    summary = {}
    for mode, rows in samples.items():
        summary[mode] = {}
        for metric in rows[0]:
            times = sorted(row[metric] for row in rows)
            summary[mode][metric] = {"median": statistics.median(times),
                                     "p95": times[math.ceil(.95 * len(times)) - 1]}
    return dict(siblings=siblings, fields=12, summary=summary, samples=samples)


if __name__ == "__main__":
    handler = partial(Handler, directory=str(ROOT / "_site"))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = p.chromium.launch(executable_path=shutil.which("chromium"))
        page = browser.new_page()
        page.goto(f"http://127.0.0.1:{server.server_port}/ui-kit/")
        page.wait_for_selector("#kit-demo canvas")
        print(json.dumps({"chromium": browser.version,
                          "cases": [compare(page, n) for n in (0, 1000)]}, indent=2))
        browser.close()
        server.shutdown()
