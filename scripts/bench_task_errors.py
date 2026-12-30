"""Compare synchronous title validation over a failed save and correction."""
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


BASE = "4887e76"
WORKLOAD = dict(pageSize=6, sessions=4, warmups=5, samples=30)

SETUP = """async ({pageSize}) => {
  const {mountTasks} = await import("./tasks.js");
  const host = document.querySelector("#host");
  mountTasks(host, {id:"bench", pageSize, tasks:[{key:"one", title:"Task A", status:"todo"}]});
  const control = action => host.querySelector('[data-gpui-action="' + action + '"]');
  const edit = control("edit"), input = control("set"), save = control("save");
  const alert = host.querySelector('[role="alert"]');
  const long = "x".repeat(121);
  function type(value) {
    input.value = value;
    input.dispatchEvent(new Event("input", {bubbles:true}));
  }
  function check(invalid) {
    const flag = input.getAttribute("aria-invalid");
    const description = input.getAttribute("aria-describedby");
    const state = JSON.parse(input.dataset.gpuiState);
    const aria = invalid
      ? flag === "true" && description === alert.id && !alert.hidden && !!alert.textContent
      : (flag === null || flag === "false") && description === null && alert.hidden;
    const metadata = (state.invalid ?? false) === invalid;
    return {aria, metadata, both:aria && metadata, focused:document.activeElement === input};
  }
  await document.fonts.ready;
  window.trial = () => {
    const title = edit.textContent === "Task A" ? "Task B" : "Task A";
    void host.offsetHeight;
    const start = performance.now();
    edit.click();
    type("");
    save.click();
    const empty = check(true);
    type("   ");
    const whitespace = check(true);
    type(long);
    const overlength = check(true);
    type(title);
    const corrected = check(false);
    save.click();
    const height = host.offsetHeight;
    const ms = +(performance.now() - start).toFixed(3);
    const checks = {empty, whitespace, overlength, corrected};
    if (!height || !Object.values(checks).every(c => c.focused) ||
        edit.textContent !== title || document.activeElement !== edit || input.value !== "")
      throw Error("Task editor focus, save or reset failed");
    return {ms, checks};
  };
}"""


def prepare(root, version):
    directory = root / version
    directory.mkdir()
    hashes = {}
    for name in ("tasks.js", "agent.js", "kit.css", "tasks.css"):
        if version == "before":
            data = subprocess.check_output(["git", "show", f"{BASE}:ui-kit/{name}"], cwd=KIT.parent)
        else:
            data = (KIT / name).read_bytes()
        (directory / name).write_bytes(data)
        hashes[name] = hashlib.sha256(data).hexdigest()
    (directory / "index.html").write_text(
        '<!doctype html><link rel="stylesheet" href="kit.css"><link rel="stylesheet" href="tasks.css">'
        '<body class="gk"><div id="host"></div></body>')
    return dict(sha256=hashes, tasks_js_bytes=(directory / "tasks.js").stat().st_size,
                samples_ms=[], correct={})


def compare(browser, port, order, results):
    pages = {}
    for version in order:
        page = pages[version] = browser.new_page(viewport=VIEWPORT)
        page.goto(f"http://127.0.0.1:{port}/{version}/")
        page.evaluate(SETUP, WORKLOAD)
    for i in range(-WORKLOAD["warmups"], WORKLOAD["samples"]):
        for version in reversed(order) if i % 2 else order:
            row = pages[version].evaluate("() => window.trial()")
            if i < 0:
                continue
            result = results[version]
            result["samples_ms"].append(row["ms"])
            for stage, checks in row["checks"].items():
                counts = result["correct"].setdefault(stage, dict(aria=0, metadata=0, both=0))
                for key in counts:
                    counts[key] += checks[key]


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
            result["summary_ms"] = summary({"cycle": result["samples_ms"]})["cycle"]
        print(json.dumps({
            "platform": platform.platform(), "chromium": chromium, "viewport": VIEWPORT,
            "baseline": BASE, **WORKLOAD, "cycles_per_build": WORKLOAD["sessions"] * WORKLOAD["samples"],
            "scope": "Headless Chromium. Alternate build order per session and per round. Edit one "
                     "task, clear, Save, enter three spaces, 121 ASCII characters, valid title, Save. "
                     "Check aria-invalid and linked alert plus data-gpui-state.invalid synchronously "
                     "after failed Save and each correction. Time edit click through final forced "
                     "layout including those checks. Exclude deferred observers, paint and mount. "
                     "Warmups and samples per session. Nearest-rank p95.",
            "results": results,
        }, separators=(",", ":")))
        if any(stage["both"] != len(results["after"]["samples_ms"])
               for stage in results["after"]["correct"].values()):
            raise SystemExit("Working tree missed a validation checkpoint")
