"""Compare equivalent immediate state publication on the same generated form."""
import json
import math
import shutil
import statistics
import threading
from functools import partial
from http.server import ThreadingHTTPServer

from playwright.sync_api import sync_playwright
from test_ui_kit import Handler, ROOT


def benchmark(page):
    return page.evaluate("""async () => {
        const {connectControls} = await import('./agent.js');
        const form = document.querySelector('#account form');
        const reveal = form.querySelector('[data-gpui-part=reveal]');
        const field = form.querySelector('[data-gpui-part=password]');
        const binding = connectControls(form);
        const original = binding.refreshSubtree;
        const blocks = {button:[], form:[]};
        const count = 200;
        try {
            for (let round = -4; round < 20; ++round) {
                const modes = round % 2 ? ['button','form'] : ['form','button'];
                for (const mode of modes) {
                    binding.refreshSubtree = mode === 'button' ? original : binding.refresh;
                    const start = performance.now();
                    for (let i = 0; i < count; ++i) {
                        reveal.click();
                        const pressed = JSON.parse(reveal.dataset.gpuiState).pressed;
                        if (pressed !== (i % 2 === 0) || pressed !== (field.type === 'text'))
                            throw Error('unexpected immediate state');
                        await Promise.resolve();
                    }
                    const elapsed = performance.now() - start;
                    if (round >= 0) blocks[mode].push(1000 * elapsed / count);
                }
            }
        } finally { binding.refreshSubtree = original; }
        return {clicksPerBlock:count, samplesUs:blocks};
    }""")


if __name__ == "__main__":
    handler = partial(Handler, directory=str(ROOT / "_site"))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as p:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = p.chromium.launch(executable_path=shutil.which("chromium"))
        page = browser.new_page(viewport={"width": 1360, "height": 900})
        page.goto(f"http://127.0.0.1:{server.server_port}/ui-kit/#example-login")
        page.wait_for_selector("#kit-demo canvas")
        report = benchmark(page)
        report["chromium"] = browser.version
        report["summaryUs"] = {
            name: {"median": statistics.median(times), "p95": sorted(times)[math.ceil(len(times)*.95)-1]}
            for name, times in report["samplesUs"].items()
        }
        print(json.dumps(report, indent=2))
        browser.close()
        server.shutdown()
