"""Measure ratio updates and unchanged calls on a generated resizable split layout."""
import argparse
from functools import partial
import hashlib
from http.server import ThreadingHTTPServer
import json
import math
from pathlib import Path
import platform
import shutil
import statistics
import tempfile
import threading

from playwright.sync_api import sync_playwright

from bench_gallery_fields import IsolatedHandler, VIEWPORT


FILES = ("agent.js", "kit.css", "shell.js", "shell.css")
WORKLOAD = dict(warmups=4, batches=40, calls_per_batch=62)

WORK = """async ({warmups, batches, calls_per_batch}) => {
  const {mountSplitLayout} = await import("./shell.js");
  const host = document.querySelector("main");
  const layout = mountSplitLayout(host, {resizable:true});
  const separator = layout.root.querySelector('[role="separator"]');
  await document.fonts.ready;
  if (host.offsetWidth !== 900 || !separator?.offsetWidth) throw Error("Expected a visible split control");
  const id = separator.dataset.gpuiId;
  const ratios = {
    change:Array.from({length:calls_per_batch}, (_,i) => 30 + i % 31),
    same:Array(calls_per_batch).fill(45)
  };
  function check(ratio) {
    const state = JSON.parse(separator.dataset.gpuiState);
    if (!id || separator.dataset.gpuiId !== id || !separator.isConnected ||
        separator.getAttribute("aria-valuenow") !== String(ratio) ||
        Number(state.valuenow) !== ratio || state.disabled !== false)
      throw Error("Inconsistent live separator state at " + ratio);
  }
  async function prime() {
    layout.setRatio(45);
    check(45);
    void layout.aside.offsetWidth;
    await Promise.resolve();
  }
  const audit = {};
  const widths = new Map();
  for (const [name, sequence] of Object.entries(ratios)) {
    await prime();
    let mutations = 0;
    const by_attribute = {};
    const observer = new MutationObserver(records => {
      mutations += records.length;
      for (const record of records) {
        const key = record.attributeName ?? record.type;
        by_attribute[key] = (by_attribute[key] ?? 0) + 1;
      }
    });
    observer.observe(host, {attributes:true, childList:true, characterData:true, subtree:true});
    for (const ratio of sequence) {
      layout.setRatio(ratio);
      check(ratio);
      const width = layout.aside.offsetWidth;
      if (!width || (widths.has(ratio) && widths.get(ratio) !== width))
        throw Error("Unstable aside geometry");
      widths.set(ratio, width);
      await Promise.resolve();
      check(ratio);
    }
    observer.disconnect();
    audit[name] = {calls:sequence.length, mutations, mutations_per_call:mutations/sequence.length, by_attribute};
  }
  for (let i=31; i<=60; i++)
    if (!(widths.get(i) > widths.get(i-1))) throw Error("Ratio failed to increase aside width");
  const samples_us = {change:[], same:[]};
  for (let i=-warmups; i<batches; i++) {
    const order = Object.keys(ratios);
    if (i % 2) order.reverse();
    for (const name of order) {
      await prime();
      const sequence = ratios[name];
      let sum = 0;
      const start = performance.now();
      for (const ratio of sequence) {
        layout.setRatio(ratio);
        sum += layout.aside.offsetWidth;
      }
      const elapsed = performance.now() - start;
      check(sequence.at(-1));
      if (sum !== sequence.reduce((total,n) => total + widths.get(n),0))
        throw Error("Unexpected measured widths");
      if (i >= 0) samples_us[name].push(+(1000 * elapsed / sequence.length).toFixed(4));
      await Promise.resolve();
    }
  }
  layout.destroy();
  if (host.childElementCount) throw Error("Retained layout");
  return {samples_us, audit, widths:Object.fromEntries(widths)};
}"""


def measure(browser, port):
    page = browser.new_page(viewport=VIEWPORT)
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    try:
        page.goto(f"http://127.0.0.1:{port}/")
        result = page.evaluate(WORK, WORKLOAD)
        if errors:
            raise RuntimeError(errors)
        return result
    finally:
        page.close()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("site", type=Path)
    site = parser.parse_args().site
    with tempfile.TemporaryDirectory() as tmp, sync_playwright() as pw:
        hashes, sizes = {}, {}
        for name in FILES:
            data = (site / "ui-kit" / name).read_bytes()
            hashes[name] = hashlib.sha256(data).hexdigest()
            sizes[name] = len(data)
            (Path(tmp) / name).write_bytes(data)
        (Path(tmp) / "index.html").write_text(
            '<!doctype html><link rel="stylesheet" href="kit.css"><link rel="stylesheet" href="shell.css">'
            '<main class="gk" style="width:900px"></main>')
        handler = partial(IsolatedHandler, directory=tmp)
        with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server:
            threading.Thread(target=server.serve_forever, daemon=True).start()
            try:
                browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
                result = measure(browser, server.server_port)
                summary = {
                    key: dict(median=statistics.median(values), p95=sorted(values)[math.ceil(.95 * len(values)) - 1])
                    for key, values in result["samples_us"].items()
                }
                print(json.dumps({
                    "platform": platform.platform(), "chromium": browser.version, "viewport": VIEWPORT,
                    "sha256": hashes, "bytes": sizes, **WORKLOAD, **result, "summary_us": summary,
                    "scope": "Headless Chromium, one resizable split in a 900 CSS pixel host. Start at "
                             "45 percent, then sweep 30 to 60 twice or repeat 45. Alternate batch order. "
                             "Time setRatio and aside.offsetWidth per call, excluding checks, deferred "
                             "observers and paint. Separately audit host subtree mutations and verify "
                             "ARIA and metadata immediately and after microtasks. Microseconds per call, "
                             "median and nearest-rank p95 of batch means.",
                }, separators=(",", ":")))
                browser.close()
            finally:
                server.shutdown()
