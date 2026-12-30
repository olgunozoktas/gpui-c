"""Compare generated code field edits before and after a required validation error."""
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

from bench_otp import FILES, IsolatedHandler, VIEWPORT


WARMUPS, BATCHES, REPEATS = 4, 40, 20
LENGTHS = dict(typing=[1, 2, 3, 4, 5, 6], invalid=[1, 2, 3, 4, 5, 4, 3, 2, 1, 0])

SETUP = """async ({lengths, repeats}) => {
  const {mountOtpInput} = await import("./otp-input.js");
  const app = mountOtpInput(document.querySelector("main"), {required:true});
  const input = app.root.querySelector('input[data-gpui-part="input"]');
  const id = input.dataset.gpuiId;
  const values = Array.from({length:7}, (_,i) => "792581".slice(0,i));
  await document.fonts.ready;
  input.focus();

  function check(size, code) {
    const card = JSON.parse(app.root.dataset.gpuiState);
    const field = JSON.parse(input.dataset.gpuiState);
    const live = app.inspect(id);
    const errors = app.errors();
    const invalid = !!code, complete = size === 6;
    if (input.value !== values[size] || !live?.focused || live.disabled || live.action !== "set" ||
        live.complete !== complete || live.invalid !== invalid ||
        card.complete !== complete || card.invalid !== invalid ||
        field.filled !== !!size || (field.invalid ?? false) !== invalid ||
        (input.ariaInvalid === "true") !== invalid || input.getAttribute("data-gpui-error") !== code ||
        errors.length !== Number(invalid) || (invalid && (errors[0].id !== id || errors[0].code !== code)))
      throw Error("Unexpected verification field or agent state");
    if ("value" in live || "value" in field || "value" in card ||
        JSON.stringify([live, errors, app.root.outerHTML]).includes(values[6]))
      throw Error("Editable data in public state");
  }
  function edit(size) {
    input.value = values[size];
    input.dispatchEvent(new Event("input", {bubbles:true}));
  }
  function seed(name) {
    app.reset();
    if (name === "invalid" && app.validate() !== false) throw Error("Expected required error");
  }
  window.audit = async () => {
    for (const [name, sizes] of Object.entries(lengths)) {
      seed(name);
      check(0, name === "invalid" ? "required" : null);
      for (const size of sizes) {
        const code = name === "invalid" ? (size ? "malformed" : "required") : null;
        edit(size);
        check(size, code);
        await Promise.resolve();
        check(size, code);
      }
      if (name === "invalid") {
        edit(6);
        check(6, null);
      }
    }
  };
  window.batch = async reverse => {
    const result = {};
    const order = Object.keys(lengths);
    if (reverse) order.reverse();
    for (const name of order) {
      const sizes = lengths[name];
      let elapsed = 0;
      for (let i=0; i<repeats; i++) {
        seed(name);
        await Promise.resolve();
        const start = performance.now();
        for (const size of sizes) {
          edit(size);
          await Promise.resolve();
        }
        elapsed += performance.now() - start;
        if (name === "invalid") check(0, "required");
        else check(6, null);
      }
      result[name] = elapsed * 1000 / (repeats * sizes.length);
    }
    return result;
  };
}"""


def prepare(site, directory):
    directory.mkdir()
    hashes, sizes = {}, {}
    for name in FILES:
        data = (site / "ui-kit" / name).read_bytes()
        hashes[name] = hashlib.sha256(data).hexdigest()
        sizes[name] = len(data)
        (directory / name).write_bytes(data)
    (directory / "index.html").write_text(
        '<!doctype html><link rel="stylesheet" href="kit.css"><link rel="stylesheet" href="otp-input.css">'
        '<main class="gk" style="width:760px"></main>')
    return dict(sha256=hashes, bytes=sizes, samples_us={key: [] for key in LENGTHS})


def compare(browser, port, results):
    pages, errors = {}, []
    for version in results:
        page = pages[version] = browser.new_page(viewport=VIEWPORT)
        page.on("pageerror", lambda _: errors.append("Verification field page error"))
        page.goto(f"http://127.0.0.1:{port}/{version}/")
        page.evaluate(SETUP, dict(lengths=LENGTHS, repeats=REPEATS))
        page.evaluate("() => window.audit()")
    for i in range(-WARMUPS, BATCHES):
        for version in reversed(pages) if i % 2 else pages:
            batch = pages[version].evaluate("reverse => window.batch(reverse)", bool(i % 2))
            if i >= 0:
                for key, value in batch.items():
                    results[version]["samples_us"][key].append(round(value, 4))
    for version, page in pages.items():
        page.evaluate("() => window.audit()")
        results[version]["summary_us"] = {
            key: dict(median=statistics.median(values), p95=sorted(values)[math.ceil(.95 * len(values)) - 1])
            for key, values in results[version]["samples_us"].items()
        }
    if errors:
        raise RuntimeError(errors[0])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    builds = vars(parser.parse_args())
    with tempfile.TemporaryDirectory() as tmp, sync_playwright() as pw:
        results = {name: prepare(root, Path(tmp) / name) for name, root in builds.items()}
        handler = partial(IsolatedHandler, directory=tmp)
        with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server:
            threading.Thread(target=server.serve_forever, daemon=True).start()
            try:
                browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
                compare(browser, server.server_port, results)
                print(json.dumps({
                    "platform": platform.platform(), "chromium": browser.version, "viewport": VIEWPORT,
                    "warmups": WARMUPS, "batches": BATCHES, "repeats": REPEATS, "lengths": LENGTHS,
                    "scope": "Headless Chromium, required field. Alternate build and sequence order per batch. "
                             "Type to completion from reset or edit and delete after rejected validation. "
                             "Time value assignment, synthetic input dispatch and microtask checkpoint in "
                             "microseconds per edit. No forced layout. Exclude setup, checks and paint. "
                             "Audit every step synchronously and after microtasks before and after timing. "
                             "Median and nearest-rank p95 of batch means.",
                    "results": results,
                }, separators=(",", ":")))
                browser.close()
            finally:
                server.shutdown()
