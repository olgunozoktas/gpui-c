"""Compare successful local callbacks including the agent publication cost."""
import argparse
import hashlib
import json
import subprocess
import shutil
import statistics
import tempfile
import threading
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import sync_playwright

from bench_account_edit import Handler, ROOT, verify

BASE = "57745bf"
WORK = """async ([mode, visible]) => {
    const fixtures = [];
    for (const name of ["baseline", "account"]) {
        const {mountAccount} = await import("./" + name + "/account.js");
        const wrapper = document.body.appendChild(document.createElement("div"));
        wrapper.hidden = !visible;
        const shadow = wrapper.attachShadow({mode:"open"});
        if (visible) {
            for (const file of ["kit.css", "shell.css", "account.css"]) {
                const link = document.createElement("link");
                link.rel = "stylesheet";
                link.href = "./" + file;
                const loaded = new Promise((resolve, reject) => {
                    link.onload = resolve;
                    link.onerror = reject;
                });
                shadow.append(link);
                await loaded;
            }
        }
        const host = shadow.appendChild(document.createElement("div"));
        host.className = "gk";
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
                if (visible && !form.offsetHeight) throw Error("Missing pending layout");
                await Promise.resolve();
                if (visible && !form.offsetHeight) throw Error("Missing success layout");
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


def setup(site):
    verify()
    (site / "index.html").write_text("<!doctype html><body></body>")
    sources = {}
    for name in ("kit.css", "shell.css", "account.css"):
        data = (ROOT / "ui-kit" / name).read_bytes()
        (site / name).write_bytes(data)
        sources[name] = hashlib.sha256(data).hexdigest()
    for variant in ("baseline", "account"):
        folder = site / variant
        folder.mkdir()
        for name in ("account.js", "shell.js", "agent.js"):
            data = (ROOT / "ui-kit" / name).read_bytes()
            if variant == "baseline":
                old = subprocess.check_output(["git", "show", f"{BASE}:ui-kit/{name}"], cwd=ROOT)
                if name == "shell.js" and old != data:
                    raise RuntimeError("Shell changed. Review paired inputs.")
                data = old
            (folder / name).write_bytes(data)
            sources[f"{variant}/{name}"] = hashlib.sha256(data).hexdigest()
    return sources


# Measure replay separately to avoid adding instrumentation to timed samples.
PROBE = """async mode => {
    const counts = {};
    for (const name of ["baseline", "account"]) {
        const {mountAccount} = await import("./" + name + "/account.js");
        const host = document.body.appendChild(document.createElement("div"));
        host.hidden = true;
        const submit = () => Promise.resolve();
        const app = mountAccount(host, {mode, onSignIn:submit, onRecover:submit});
        const form = host.querySelector("form");
        const [email, password] = form.querySelectorAll("input");
        email.value = "sample@example.invalid";
        if (password) password.value = "offline sample";
        await Promise.resolve();
        let reads = 0;
        for (const el of form.querySelectorAll("button,input")) {
            const read = el.getAttribute;
            el.getAttribute = function(key) {
                if (key === "aria-busy") reads++;
                return read.call(this, key);
            };
        }
        form.requestSubmit();
        await Promise.resolve();
        await Promise.resolve();
        counts[name] = reads;
        app.destroy();
        host.remove();
    }
    return counts;
}"""


def run(site, visible):
    sources = setup(site)
    with ThreadingHTTPServer(("127.0.0.1", 0), partial(Handler, directory=str(site))) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        cases = [dict(mode=mode, runs=[]) for mode in ("login", "forgot-password")]
        for trial in range(3):
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            version = browser.version
            page = browser.new_page(viewport={"width": 1280, "height": 900})
            page.goto(f"http://127.0.0.1:{server.server_port}/")
            for case in cases if trial % 2 == 0 else reversed(cases):
                case["runs"].append(page.evaluate(WORK, [case["mode"], visible]))
                if trial == 0:
                    case["control_busy_reads"] = page.evaluate(PROBE, case["mode"])
            browser.close()
        for case in cases:
            case["median_us"] = {key: statistics.median(
                value for run in case["runs"] for value in run[key]
            ) for key in ("baseline", "account")}
        print(json.dumps(dict(chromium=version, baseline=BASE, sources=sources,
                              layout="Forced pending and success, 1280x900" if visible else "Hidden",
                              workload="Three launches, each 24 paired blocks of 25 submits after 4 warmups. No network or presentation.",
                              cases=cases), indent=2))
        server.shutdown()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        parser = argparse.ArgumentParser(description=__doc__)
        parser.add_argument("--visible", action="store_true")
        run(Path(tmp), parser.parse_args().visible)
