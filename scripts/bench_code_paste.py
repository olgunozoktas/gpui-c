"""Compare synthetic formatted pastes into a fully selected gallery code field."""
import argparse
from functools import partial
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

from bench_gallery_fields import BATCHES, IsolatedHandler, prepare, REPEATS, VIEWPORT, WARMUPS


EXTRA = 16384
SETUP = """async ({repeats, extra}) => {
  const {mountFields} = await import("./fields.js");
  const host = document.querySelector("main");
  mountFields(host);
  await document.fonts.ready;
  const card = host.querySelector('[data-gpui-scope="otp-input"]');
  const field = card.querySelector('input[type="password"]');
  const expected = "123456";
  const formatted = expected.slice(0,3) + " - " + expected.slice(3);
  const payloads = {formatted, long:formatted + "7".repeat(extra)};
  const id = field.dataset.gpuiId;
  let inputs = 0;
  host.addEventListener("input", e => { if (e.target === field) inputs++; });
  field.focus();

  window.batch = async reverse => {
    const result = {};
    const keys = Object.keys(payloads);
    if (reverse) keys.reverse();
    for (const key of keys) {
      let elapsed = 0;
      for (let i=0; i<repeats; i++) {
        field.value = "0".repeat(6);
        field.dispatchEvent(new Event("input", {bubbles:true}));
        field.select();
        if (field.selectionStart !== 0 || field.selectionEnd !== 6)
          throw Error("Expected the full prior code to be selected");
        const clipboardData = new DataTransfer();
        clipboardData.setData("text/plain", payloads[key]);
        const event = new ClipboardEvent("paste", {clipboardData, bubbles:true, cancelable:true});
        inputs = 0;
        const start = performance.now();
        field.dispatchEvent(event);
        elapsed += performance.now() - start;
        const state = JSON.parse(field.dataset.gpuiState);
        const metadata = JSON.stringify([field.dataset, card.dataset]);
        if (!event.defaultPrevented || inputs !== 1 || field.value !== expected ||
            field.selectionStart !== 6 || field.selectionEnd !== 6 || document.activeElement !== field ||
            !field.validity.valid || field.ariaInvalid === "true" || field.hasAttribute("data-gpui-error") ||
            !id || field.dataset.gpuiId !== id || field.dataset.gpuiAction !== "set" ||
            state.filled !== true || state.disabled !== false || state.invalid || "value" in state ||
            JSON.parse(card.dataset.gpuiState).complete !== true || metadata.includes(expected))
          throw Error("Unexpected paste result, events or public metadata");
        await Promise.resolve();
      }
      result[key] = elapsed*1000/repeats;
    }
    return result;
  };
}"""


def compare(browser, port, results):
    pages, errors = {}, []
    for version in results:
        results[version]["samples_us"] = dict(formatted=[], long=[])
        page = pages[version] = browser.new_page(viewport=VIEWPORT)
        page.on("pageerror", lambda _: errors.append("Gallery page error"))
        page.goto(f"http://127.0.0.1:{port}/{version}/")
        page.evaluate(SETUP, dict(repeats=REPEATS, extra=EXTRA))
    for i in range(-WARMUPS, BATCHES):
        for version in reversed(pages) if i % 2 else pages:
            batch = pages[version].evaluate("reverse => window.batch(reverse)", bool(i % 2))
            if i >= 0:
                for key, value in batch.items():
                    results[version]["samples_us"][key].append(round(value, 4))
    if errors:
        raise RuntimeError(errors[0])
    for result in results.values():
        result["summary_us"] = {
            key: dict(median=statistics.median(values), p95=sorted(values)[math.ceil(.95 * len(values)) - 1])
            for key, values in result["samples_us"].items()
        }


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
                    "warmups": WARMUPS, "batches": BATCHES, "repeats": REPEATS, "extra_digits": EXTRA,
                    "scope": "Headless Chromium, isolated mountFields. Alternate build and payload "
                             "order by batch. Fully select an existing six-digit code, then dispatch "
                             "a synthetic paste of six formatted digits or the same with extra digits. "
                             "Microseconds per synchronous dispatch including input handling. Exclude "
                             "preparation, validation, deferred observers, system clipboard and paint. "
                             "Median and nearest-rank p95 of batch means.",
                    "results": results,
                }, separators=(",", ":")))
                browser.close()
            finally:
                server.shutdown()
