"""Paired account input benchmark. Requires the recorded baseline in local git."""
import argparse
import hashlib
import json
import math
import shutil
import statistics
import subprocess
import tempfile
import threading
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path

from playwright.sync_api import sync_playwright
from test_ui_kit import Handler, ROOT
from verify_kit import verify

BASE = "cfcaed0e9b64806854bc3c9764dc8d50c4526883"


def setup(site, base=BASE):
    verify()
    (site / "index.html").write_text('<!doctype html><html lang="en"><title>Input benchmark</title><body></body>')
    sources = {}
    for name in ("agent.js", "shell.js", "account.js"):
        current = (ROOT / "ui-kit" / name).read_bytes()
        old = subprocess.check_output(["git", "show", f"{base}:ui-kit/{name}"], cwd=ROOT)
        if name != "account.js" and current != old:
            raise RuntimeError("Shared dependencies differ. Review baseline before comparing.")
        (site / name).write_bytes(current)
        if name == "account.js":
            (site / "baseline.js").write_bytes(old)
            for key, data in (("baseline", old), ("candidate", current)):
                sources[key] = dict(bytes=len(data), sha256=hashlib.sha256(data).hexdigest())
    return sources


def measure(page, mode, status):
    result = page.evaluate("""async ([mode, status]) => {
        const modules = {baseline:await import('./baseline.js'), candidate:await import('./account.js')};
        const fixtures = {};
        const count = 100;
        const values = status === 'idle' ? ['one@example.invalid','two@example.invalid'] : ['draftOneIncomplete','draftTwoIncomplete'];
        for (const [key, mod] of Object.entries(modules)) {
            // Each module has its own ID counter. Isolate label and error references.
            const wrapper = document.body.appendChild(document.createElement('div'));
            wrapper.hidden = true;
            const host = wrapper.attachShadow({mode:'open'}).appendChild(document.createElement('div'));
            const app = mod.mountAccount(host, {mode});
            const form = host.querySelector('form');
            const input = form.querySelector('input');
            const id = input.dataset.gpuiId;
            const edit = i => {
                input.value = values[i % 2];
                input.dispatchEvent(new Event('input', {bubbles:true}));
            };
            const check = () => {
                const meta = JSON.parse(input.dataset.gpuiState);
                if (!meta.filled || !!meta.invalid !== (status === 'invalid') ||
                    JSON.parse(form.dataset.gpuiState).status !== status || id !== input.dataset.gpuiId)
                    throw Error('unexpected metadata');
            };
            edit(0);
            if (status === 'invalid') form.requestSubmit();
            await Promise.resolve();
            check();
            // Count mutations separately so the measurement observer is not timed.
            const observer = new MutationObserver(()=>{});
            observer.observe(form,{subtree:true, attributes:true, childList:true, characterData:true});
            edit(1);
            check();
            const writes = observer.takeRecords().length;
            observer.disconnect();
            await Promise.resolve();
            fixtures[key] = {host, app, edit, check, writes, samples:[]};
        }
        for (let round=-4; round<20; ++round) {
            for (const key of round%2 ? ['baseline','candidate'] : ['candidate','baseline']) {
                const {edit,check,samples} = fixtures[key];
                const start = performance.now();
                for (let i=0; i<count; ++i) {
                    edit(i);
                    check();
                    await Promise.resolve();
                }
                const duration = performance.now()-start;
                check();
                if (round>=0) samples.push(1000*duration/count);
            }
        }
        const data = {};
        for (const [key,{host,app,writes,samples}] of Object.entries(fixtures)) {
            if (values.some(v => host.outerHTML.includes(v))) throw Error('private state');
            app.destroy();
            if (host.childElementCount) throw Error('teardown');
            host.getRootNode().host.remove();
            data[key] = {mutations:writes, samplesUs:samples};
        }
        return data;
    }""", [mode, status])
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", default=BASE, help="Trusted local git revision")
    args = parser.parse_args()
    base = subprocess.check_output(["git", "rev-parse", "--verify", "--end-of-options",
                                    args.base + "^{commit}"], cwd=ROOT, text=True).strip()
    with tempfile.TemporaryDirectory() as directory:
        sources = setup(Path(directory), base)
        handler = partial(Handler, directory=directory)
        with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as p:
            threading.Thread(target=server.serve_forever, daemon=True).start()
            cases = [dict(mode=mode, status=status, runs=[]) for mode in ("login", "forgot-password")
                     for status in ("idle", "invalid")]
            for trial in range(3):
                browser = p.chromium.launch(executable_path=shutil.which("chromium"))
                version = browser.version
                page = browser.new_page()
                page.goto(f"http://127.0.0.1:{server.server_port}/")
                for case in cases[trial:] + cases[:trial]:
                    case["runs"].append(measure(page, case["mode"], case["status"]))
                browser.close()
            for case in cases:
                for key in ("baseline", "candidate"):
                    groups = [run[key] for run in case["runs"]]
                    samples = sorted(x for group in groups for x in group["samplesUs"])
                    mutations = {group["mutations"] for group in groups}
                    if len(mutations) != 1:
                        raise RuntimeError("Inconsistent mutation counts")
                    case[key] = dict(mutations=mutations.pop(), medianUs=statistics.median(samples),
                                     p95Us=samples[math.ceil(.95 * len(samples))-1])
            print(json.dumps(dict(baseline=base, chromium=version, sources=sources,
                                  editsPerBlock=100, cases=cases), indent=2))
            server.shutdown()
