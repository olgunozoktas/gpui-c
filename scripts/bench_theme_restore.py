"""Measure unchanged persisted pageshow handling in isolated docs headers."""
from functools import partial
import hashlib
from http.server import ThreadingHTTPServer
import json
import math
from pathlib import Path
import platform
import shutil
import statistics
import subprocess
import tempfile
import threading

from playwright.sync_api import sync_playwright

from bench_tasks import Handler, VIEWPORT


BASE = "3809c23"
PATHS = ("local", "session", "memory")
ROOT = Path(__file__).resolve().parents[1]
SCRIPT = "docs/kit-site/theme.js"
WORKLOAD = dict(sessions=4, warmups=4, samples=20, restores_per_batch=250)
HEADERS = {
    "core": """<header><button type="button" id="theme-toggle" data-gpui-id="docs-theme"
      data-gpui-action="activate" data-gpui-actions='["activate"]'
      data-gpui-state='{"disabled":false}' title="Toggle Light / Dark theme">Light</button></header>""",
    "reference": """<header><button id="theme" data-gpui-id="docs-mast-theme-button-1"
      data-gpui-action="activate" data-gpui-actions='["activate"]' aria-label="Toggle theme"
      aria-pressed="false"><svg></svg></button></header><div class="gk" id="preview" data-mode="dark"></div>""",
}

SETUP = """count => {
  const root = document.documentElement;
  const button = document.querySelector("header button");
  const preview = document.getElementById("preview");
  const key = "gk-docs-theme";
  let changes = 0, fallback = false, expectedChanges = 4;
  window.addEventListener("gpui-theme", () => changes++);
  function restore() {
    window.dispatchEvent(new PageTransitionEvent("pageshow", {persisted:true}));
  }
  window.check = (mode, expected) => {
    const dark = mode === "dark";
    const state = JSON.parse(button.dataset.gpuiState);
    if (root.dataset.theme !== mode || button.dataset.gpuiTheme !== mode ||
        changes !== expected || state.disabled !== false ||
        (expected && localStorage.getItem(key) !== (fallback ? "light" : mode)))
      throw Error("Incorrect theme state or change event count");
    if (preview) {
      if (preview.dataset.mode !== mode || button.ariaPressed !== String(dark) || state.pressed !== dark)
        throw Error("Incorrect reference preview or pressed metadata");
    } else if (button.textContent !== (dark ? "Light" : "Dark")) {
      throw Error("Incorrect core toggle label");
    }
  };
  window.check("dark", 0);
  window.verifyRestore = () => {
    localStorage.setItem(key, "light");
    restore();
    window.check("light", 3);
    localStorage.setItem(key, "dark");
    restore();
    window.check("dark", 4);
  };
  window.configure = path => {
    if (path === "local") return;
    localStorage.setItem(key, "light");
    sessionStorage.removeItem(key);
    restore();
    window.check("light", ++expectedChanges);
    const write = Storage.prototype.setItem;
    Storage.prototype.setItem = function(k, v) {
      if (k === key && (this === localStorage || path === "memory"))
        throw new DOMException("Full", "QuotaExceededError");
      return write.call(this, k, v);
    };
    try { button.click(); } finally { Storage.prototype.setItem = write; }
    fallback = true;
    expectedChanges++;
    const record = sessionStorage.getItem(key);
    if (path === "memory" ? record !== null : !record?.startsWith("dark@light"))
      throw Error("Unexpected fallback record");
    restore();
    window.check("dark", expectedChanges);
  };
  const observer = new MutationObserver(() => {});
  observer.observe(root, {subtree:true, attributes:true, childList:true, characterData:true});
  window.batch = () => {
    observer.takeRecords();
    const start = performance.now();
    for (let i=0; i<count; i++) restore();
    const elapsed = performance.now() - start;
    const mutations = observer.takeRecords().length;
    window.check("dark", expectedChanges);
    if (mutations) throw Error("Unexpected unchanged writes");
    return {ms:+(elapsed/count).toFixed(7), mutations};
  };
}"""


def prepare(root, version):
    directory = root / version
    directory.mkdir()
    data = (subprocess.check_output(["git", "show", f"{BASE}:{SCRIPT}"], cwd=ROOT)
            if version == "before" else (ROOT / SCRIPT).read_bytes())
    (directory / "theme.js").write_bytes(data)
    result = dict(sha256=hashlib.sha256(data).hexdigest(), bytes=len(data))
    for name, header in HEADERS.items():
        (directory / f"{name}.html").write_text(
            '<!doctype html><script src="theme.js"></script><body>' + header)
        for path in PATHS:
            result[name + "_" + path] = dict(samples_ms_per_restore=[], mutations_per_batch=[])
    return result


def compare(browser, port, order, name, results):
    pages = {}
    for version in order:
        page = pages[version] = browser.new_page(viewport=VIEWPORT)
        page.goto(f"http://127.0.0.1:{port}/{version}/{name}.html")
        page.evaluate(SETUP, WORKLOAD["restores_per_batch"])
        for n, mode in enumerate(("light", "dark"), 1):
            page.locator("header button").click()
            page.evaluate("args => window.check(...args)", [mode, n])
        page.evaluate("() => window.verifyRestore()")
    for path in PATHS:
        for page in pages.values():
            page.evaluate("path => window.configure(path)", path)
        for i in range(-WORKLOAD["warmups"], WORKLOAD["samples"]):
            for version in reversed(order) if i % 2 else order:
                sample = pages[version].evaluate("() => window.batch()")
                if i >= 0:
                    row = results[version][name + "_" + path]
                    row["samples_ms_per_restore"].append(sample["ms"])
                    row["mutations_per_batch"].append(sample["mutations"])
    for page in pages.values():
        page.close()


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
                    for name in HEADERS:
                        compare(browser, server.server_port, versions[::-1] if run % 2 else versions, name, results)
                    browser.close()
            finally:
                server.shutdown()
        for result in results.values():
            for row in (result[name + "_" + path] for name in HEADERS for path in PATHS):
                samples = sorted(row["samples_ms_per_restore"])
                row["summary_ms_per_restore"] = dict(median=statistics.median(samples),
                                                      p95=samples[math.ceil(0.95 * len(samples)) - 1])
                total = row["mutations_total"] = sum(row["mutations_per_batch"])
                row["mutations_per_restore"] = total / (len(samples) * WORKLOAD["restores_per_batch"])
        print(json.dumps({
            "platform": platform.platform(), "chromium": chromium, "viewport": VIEWPORT,
            "baseline": BASE, **WORKLOAD,
            "scope": "Headless Chromium, isolated headers and theme.js. Alternate build order per "
                     "session and batch. Time synthetic persisted pageshow creation and dispatch "
                     "with unchanged dark theme and MutationObserver active. Local, session then memory. "
                     "Fallback restores override saved light. Failed writes only during setup. Count all "
                     "subtree mutation records including same-value writes. Exclude record collection, "
                     "checks, layout, paint and actual browser cache navigation. Warmups and samples "
                     "per session per header. Median and nearest-rank p95 of batch means.",
            "results": results,
        }, separators=(",", ":")))
