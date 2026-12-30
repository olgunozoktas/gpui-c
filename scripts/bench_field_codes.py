"""Measure synchronous error code coverage and login validation work."""
from functools import partial
import hashlib
from http.server import ThreadingHTTPServer
import json
from pathlib import Path
import platform
import shutil
import subprocess
import tempfile
import threading

from playwright.sync_api import sync_playwright

from bench_task_mutation import Handler, KIT, VIEWPORT, summary


BASE = "230bb06"
WORKLOAD = dict(sessions=4, warmups=5, samples=30)

SETUP = """async () => {
  const {mountAccount} = await import("./account.js");
  const host = document.querySelector("main");
  await document.fonts.ready;
  window.trial = () => {
    const app = mountAccount(host, {mode:"login"});
    const form = host.querySelector("form");
    const email = form.querySelector('input[type="email"]');
    const password = form.querySelector('input[type="password"]');
    const fields = [email, password];
    const times = {};
    const counts = {invalid:0, matched:0, valid:0, cleared:0};
    function step(name, action, expected) {
      void host.offsetHeight;
      const start = performance.now();
      action();
      const height = host.offsetHeight;
      times[name] = +(performance.now() - start).toFixed(3);
      const errors = app.errors();
      if (!height || errors.length !== expected.filter(Boolean).length)
        throw Error("Unexpected error count at " + name);
      for (const [i, field] of fields.entries()) {
        const entry = errors.find(e => e.id === field.dataset.gpuiId);
        const code = entry?.code ?? null;
        if (!field.getClientRects().length || code !== expected[i] ||
            (field.ariaInvalid === "true") !== !!code)
          throw Error("Unexpected field state at " + name);
        const attr = field.getAttribute("data-gpui-error");
        if (code) {
          counts.invalid++;
          if (attr === code) counts.matched++;
        } else {
          counts.valid++;
          if (attr === null) counts.cleared++;
        }
      }
    }
    function edit(field, value) {
      field.value = value;
      field.dispatchEvent(new Event("input", {bubbles:true}));
    }
    step("submit", () => form.requestSubmit(), ["required", "required"]);
    if (document.activeElement !== email) throw Error("Missing first error focus");
    step("malformed", () => edit(email, "incomplete"), ["malformed", "required"]);
    step("email", () => edit(email, "trial@example.invalid"), [null, "required"]);
    step("password", () => edit(password, "x"), [null, null]);
    times.cycle = +Object.values(times).reduce((a,b) => a+b, 0).toFixed(3);
    app.destroy();
    if (host.childElementCount) throw Error("Retained account root");
    return {times, counts};
  };
}"""


def prepare(root, version):
    directory = root / version
    directory.mkdir()
    hashes = {}
    for name in ("account.js", "agent.js", "shell.js", "kit.css", "shell.css", "account.css"):
        if version == "before":
            data = subprocess.check_output(["git", "show", f"{BASE}:ui-kit/{name}"], cwd=KIT.parent)
        else:
            data = (KIT / name).read_bytes()
        (directory / name).write_bytes(data)
        hashes[name] = hashlib.sha256(data).hexdigest()
    styles = "".join(f'<link rel="stylesheet" href="{name}">' for name in hashes if name.endswith(".css"))
    (directory / "index.html").write_text('<!doctype html>' + styles + '<main class="gk"></main>')
    return dict(sha256=hashes, samples_ms={}, counts={})


def compare(browser, port, order, results):
    pages = {}
    for version in order:
        page = pages[version] = browser.new_page(viewport=VIEWPORT)
        page.goto(f"http://127.0.0.1:{port}/{version}/")
        page.evaluate(SETUP)
    for i in range(-WORKLOAD["warmups"], WORKLOAD["samples"]):
        for version in reversed(order) if i % 2 else order:
            row = pages[version].evaluate("() => window.trial()")
            if i < 0:
                continue
            result = results[version]
            for stage, elapsed in row["times"].items():
                result["samples_ms"].setdefault(stage, []).append(elapsed)
            for key, count in row["counts"].items():
                result["counts"][key] = result["counts"].get(key, 0) + count


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp, sync_playwright() as pw:
        versions = ("before", "after")
        results = {v: prepare(Path(tmp), v) for v in versions}
        handler = partial(Handler, directory=tmp)
        with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server:
            threading.Thread(target=server.serve_forever, daemon=True).start()
            try:
                for run in range(WORKLOAD["sessions"]):
                    browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
                    chromium = browser.version
                    compare(browser, server.server_port, versions[::-1] if run % 2 else versions, results)
                    browser.close()
            finally:
                server.shutdown()
        for result in results.values():
            result["summary_ms"] = summary(result["samples_ms"])
        print(json.dumps({
            "platform": platform.platform(), "chromium": chromium, "viewport": VIEWPORT,
            "baseline": BASE, **WORKLOAD, "cycles_per_build": WORKLOAD["sessions"] * WORKLOAD["samples"],
            "scope": "Headless Chromium. Alternate build order per session and per round. Blank login "
                     "submit, malformed email, corrected email, nonempty password. After each action "
                     "count visible invalid fields matching errors() via data-gpui-error and valid fields "
                     "without the attribute. Cycle sums four synchronous actions through forced layout. "
                     "Exclude mount, checks, deferred observers and paint. Warmups and samples per "
                     "session. Nearest-rank p95.",
            "results": results,
        }, separators=(",", ":")))
        counts = results["after"]["counts"]
        if counts["matched"] != counts["invalid"] or counts["cleared"] != counts["valid"]:
            raise SystemExit("Working tree field code mismatch")
