"""Compare successful local callbacks including the agent publication cost."""
import json
import shutil
import statistics
import tempfile
import threading
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import sync_playwright

from bench_account_edit import Handler, setup

BASE = "7bb4287"
WORK = """async mode => {
    const fixtures = [];
    for (const name of ["baseline", "account"]) {
        const {mountAccount} = await import("./" + name + ".js");
        const wrapper = document.body.appendChild(document.createElement("div"));
        wrapper.hidden = true;
        const host = wrapper.attachShadow({mode:"open"}).appendChild(document.createElement("div"));
        let calls = 0, signal;
        function submit(data, context) {
            calls++;
            signal = context?.signal;
            return Promise.resolve();
        }
        const app = mountAccount(host, {mode, onSignIn:submit, onRecover:submit});
        const form = host.querySelector("form");
        const [email, password] = form.querySelectorAll("input");
        const samples = [];
        fixtures.push({name, samples, async block() {
            const start = performance.now();
            for (let i = 0; i < 25; i++) {
                email.value = "sample@example.invalid";
                if (password) password.value = "offline sample";
                form.requestSubmit();
                await Promise.resolve();
                if (JSON.parse(form.dataset.gpuiState).status !== "success" ||
                    email.value || password?.value) throw Error("incomplete submit");
                await Promise.resolve();
            }
            const us = (performance.now() - start) * 1000 / 25;
            if (calls !== 25 || (name === "account" && !(signal instanceof AbortSignal)))
                throw Error("invalid callback");
            calls = 0;
            return us;
        }, destroy() { app.destroy(); wrapper.remove(); }});
    }
    for (let block = -4; block < 24; block++) {
        for (const fixture of block % 2 ? fixtures : [...fixtures].reverse()) {
            const duration = await fixture.block();
            if (block >= 0) fixture.samples.push(duration);
        }
    }
    for (const fixture of fixtures) fixture.destroy();
    return Object.fromEntries(fixtures.map(f => [f.name, f.samples]));
}"""


def run(site):
    sources = setup(site, BASE)
    with ThreadingHTTPServer(("127.0.0.1", 0), partial(Handler, directory=str(site))) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        cases = [dict(mode=mode, runs=[]) for mode in ("login", "forgot-password")]
        for trial in range(3):
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            version = browser.version
            page = browser.new_page()
            page.goto(f"http://127.0.0.1:{server.server_port}/")
            for case in cases if trial % 2 == 0 else reversed(cases):
                case["runs"].append(page.evaluate(WORK, case["mode"]))
            browser.close()
        for case in cases:
            case["median_us"] = {key: statistics.median(
                value for run in case["runs"] for value in run[key]
            ) for key in ("baseline", "account")}
        print(json.dumps(dict(chromium=version, baseline=BASE, sources=sources,
                              workload="Hidden local success. Three launches, each 24 paired blocks of 25 submits after 4 warmups. No network or presentation.",
                              cases=cases), indent=2))
        server.shutdown()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        run(Path(tmp))
