"""Compare isolated generated gallery fields on two built documentation sites."""
import argparse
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
from functools import partial

from playwright.sync_api import sync_playwright

from bench_tasks import Handler, VIEWPORT


WARMUPS, BATCHES, REPEATS = 4, 40, 20

SETUP = """async repeats => {
  const {mountFields} = await import("./fields.js");
  const host = document.querySelector("main");
  const gallery = mountFields(host);
  await document.fonts.ready;
  const cards = Array.from(host.querySelectorAll('[data-gpui-part="field"]'));
  if (cards.length !== 14) throw Error("Expected 14 gallery fields");
  const control = card => card.querySelector('[data-gpui-part="control"]');
  const quantity = cards.find(el => el.dataset.gpuiScope === "number-input");
  const number = control(quantity);
  const state = el => JSON.parse(el.dataset.gpuiState);
  const snapshot = () => JSON.stringify(cards.map(card => {
    const node = control(card);
    const metadata = Array.from(card.querySelectorAll("input,select,button,[role=radiogroup]"),
      el => [el.dataset.gpuiId, el.dataset.gpuiAction, state(el), el.checked]);
    return [state(card), node.value, node.selectedIndex, node.ariaPressed, metadata];
  }));
  const initial = snapshot();
  function edit(node, value) {
    node.value = value;
    node.dispatchEvent(new Event("input", {bubbles:true}));
  }
  function checkNumber(changed) {
    const value = state(number), card = state(quantity);
    if (!card.filled || !card.valid || card.changed !== changed ||
        number.value !== (changed ? "27" : "3") || value.disabled !== false ||
        ("value" in value && value.value !== number.valueAsNumber))
      throw Error("Unexpected quantity or metadata");
  }
  window.audit = async () => {
    checkNumber(false);
    for (const card of cards) {
      const el = control(card);
      const before = card.dataset.gpuiState;
      if (el.matches("[role=radiogroup]")) el.querySelectorAll("input")[1].click();
      else if (el.matches("button")) el.click();
      else if (el.matches("select")) edit(el, el.options[1].value);
      else if (el.readOnly) el.dispatchEvent(new KeyboardEvent("keydown", {key:"a", ctrlKey:true}));
      else edit(el, ({number:"27", color:"#123456", date:"2024-02-29", time:"11:30",
                      password:"123456"})[el.type] ?? "sample");
      if (before === card.dataset.gpuiState) throw Error("Unchanged card " + card.dataset.gpuiScope);
    }
    checkNumber(true);
    gallery.reset();
    checkNumber(false);
    if (snapshot() !== initial) throw Error("Reset did not restore initial controls and metadata");
    await Promise.resolve();
    if (snapshot() !== initial) throw Error("Metadata changed after reset");
  };
  window.batch = async () => {
    let setTime = 0, resetTime = 0;
    for (let i=0; i<repeats; i++) {
      let start = performance.now();
      edit(number, "27");
      setTime += performance.now() - start;
      checkNumber(true);
      start = performance.now();
      gallery.reset();
      resetTime += performance.now() - start;
      checkNumber(false);
      await Promise.resolve();
    }
    return {number:setTime*1000/repeats, reset:resetTime*1000/repeats};
  };
}"""


class IsolatedHandler(Handler):
    def end_headers(self):
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        super().end_headers()


def prepare(site, directory):
    directory.mkdir()
    hashes = {}
    names = ["fields.js", "agent.js", "kit.css"]
    if (site / "ui-kit/code-edit.js").exists():
        names.append("code-edit.js")
    for name in names:
        data = (site / "ui-kit" / name).read_bytes()
        hashes[name] = hashlib.sha256(data).hexdigest()
        (directory / name).write_bytes(data)
    (directory / "index.html").write_text(
        '<!doctype html><link rel="stylesheet" href="kit.css"><main class="gk"></main>')
    return dict(sha256=hashes, samples_us=dict(number=[], reset=[]))


def compare(browser, port, results):
    pages, errors = {}, []
    for version in results:
        page = pages[version] = browser.new_page(viewport=VIEWPORT)
        page.on("pageerror", lambda error: errors.append(str(error)))
        page.goto(f"http://127.0.0.1:{port}/{version}/")
        page.evaluate(SETUP, REPEATS)
        page.evaluate("() => window.audit()")
    for i in range(-WARMUPS, BATCHES):
        for version in reversed(pages) if i % 2 else pages:
            batch = pages[version].evaluate("() => window.batch()")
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
        raise RuntimeError(errors)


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
                    "warmups": WARMUPS, "batches": BATCHES, "repeats": REPEATS,
                    "scope": "Headless Chromium, isolated mountFields. Alternate build order per batch. "
                             "Time quantity assignment plus bubbling input and 14-field reset separately "
                             "in microseconds. Exclude setup, checks, deferred observers, layout and paint. "
                             "Audit all 14 edited fields before and after measurement. Median and "
                             "nearest-rank p95 of batch means.",
                    "results": results,
                }, separators=(",", ":")))
                browser.close()
            finally:
                server.shutdown()
