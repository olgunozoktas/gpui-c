"""Benchmark inspection and lifecycle of a generated verification code field."""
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


FILES = ("agent.js", "kit.css", "otp-input.js", "otp-input.css", "code-edit.js")
WORKLOAD = dict(warmups=4, batches=30, inspections=500, cycles=50)

WORK = """async ({warmups, batches, inspections, cycles}) => {
  const {mountOtpInput} = await import("./otp-input.js");
  const host = document.querySelector("main");
  const mount = () => mountOtpInput(host, {required:true});
  const app = mount();
  const input = host.querySelector('input[data-gpui-part="input"]');
  const id = input.dataset.gpuiId;
  const options = {bounds:true, colors:true};
  const inspect = () => app.inspect(id);
  const detailed = () => app.inspect(id, options);
  const sample = "792581";
  function checkPrivacy() {
    const publicData = JSON.stringify([inspect(), detailed(), app.errors(), host.outerHTML]);
    if (publicData.includes(sample) || "value" in inspect())
      throw Error("Editable data in public metadata");
  }
  if (!id || input.dataset.gpuiAction !== "set" || app.errors().length)
    throw Error("Unexpected initial field state");
  app.validate();
  const errors = app.errors();
  if (errors.length !== 1 || errors[0].id !== id || errors[0].code !== "required")
    throw Error("Required error missing");
  input.value = sample;
  input.dispatchEvent(new Event("input", {bubbles:true}));
  app.validate();
  input.focus();
  await document.fonts.ready;
  if (input.value !== sample || app.errors().length) throw Error("Valid correction failed");
  checkPrivacy();
  const plain = inspect(), full = detailed();
  if (plain.id !== id || plain.disabled || !plain.focused || plain.bounds || plain.colors ||
      !(full.bounds?.width > 0 && full.bounds.height > 0) ||
      !full.colors?.color || !full.colors.backgroundColor)
    throw Error("Unexpected inspection result");
  const {bounds, colors, ...shared} = full;
  if (JSON.stringify(shared) !== JSON.stringify(plain)) throw Error("Snapshots disagree");

  const samples = {inspect:[], bounds_colors:[], mount_destroy:[]};
  const methods = {inspect, bounds_colors:detailed};
  for (let i=-warmups; i<batches; i++) {
    const order = Object.keys(methods);
    if (i % 2) order.reverse();
    for (const name of order) {
      const read = methods[name];
      const expected = JSON.stringify(name === "inspect" ? plain : full);
      const values = new Array(inspections);
      const start = performance.now();
      for (let j=0; j<inspections; j++) values[j] = read();
      const us = (performance.now() - start) * 1000 / inspections;
      if (values.some(value => JSON.stringify(value) !== expected))
        throw Error("Inspection changed during measurement");
      if (i >= 0) samples[name].push(+us.toFixed(4));
    }
  }
  checkPrivacy();
  app.reset();
  if (input.value || app.errors().length) throw Error("Reset failed");
  app.destroy();
  if (host.childNodes.length || app.inspect(id) !== null) throw Error("Stale control after destroy");

  for (let i=-warmups; i<batches; i++) {
    const start = performance.now();
    for (let j=0; j<cycles; j++) mount().destroy();
    const us = (performance.now() - start) * 1000 / cycles;
    if (host.childNodes.length) throw Error("Retained root");
    if (i >= 0) samples.mount_destroy.push(+us.toFixed(4));
    await Promise.resolve();
  }
  return samples;
}"""


def measure(browser, port):
    page = browser.new_page(viewport=VIEWPORT)
    errors = []
    page.on("pageerror", lambda _: errors.append("Unexpected field page error"))
    try:
        page.goto(f"http://127.0.0.1:{port}/")
        samples = page.evaluate(WORK, WORKLOAD)
        if errors:
            raise RuntimeError(errors[0])
        return samples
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
            '<!doctype html><link rel="stylesheet" href="kit.css"><link rel="stylesheet" href="otp-input.css">'
            '<main class="gk" style="width:760px"></main>')
        handler = partial(IsolatedHandler, directory=tmp)
        with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server:
            threading.Thread(target=server.serve_forever, daemon=True).start()
            try:
                browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
                samples = measure(browser, server.server_port)
                summary = {
                    key: dict(median=statistics.median(values), p95=sorted(values)[math.ceil(.95 * len(values)) - 1])
                    for key, values in samples.items()
                }
                print(json.dumps({
                    "platform": platform.platform(), "chromium": browser.version, "viewport": VIEWPORT,
                    "sha256": hashes, "bytes": sizes, **WORKLOAD, "samples_us": samples, "summary_us": summary,
                    "scope": "Headless Chromium. Alternate inspection order on one focused, filled required "
                             "input with clean layout. Bounds and computed colors requested together. "
                             "Separate synchronous required mount and destroy cycles on the same empty host. "
                             "Exclude imports, checks, deferred observers and paint. Microseconds per call "
                             "or cycle. Median and nearest-rank p95 of batch means.",
                }, separators=(",", ":")))
                browser.close()
            finally:
                server.shutdown()
