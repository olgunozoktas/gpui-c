"""Compare visible Status inspection with a precomputed DOM selector plus inspect()."""
import argparse
from http.server import ThreadingHTTPServer
import json
from pathlib import Path
import shutil
import threading

from playwright.sync_api import sync_playwright
from serve_static import make_handler


PROBE = """run => {
  const {instance: api, runtime} = window.__gpuiDocs;
  const canvas = api.canvas;
  const {firstRow, endRow} = JSON.parse(canvas.dataset.gpuiState);
  if (canvas.width !== 800 || canvas.height !== 500 || firstRow !== 0 || endRow !== 19)
    throw Error("unexpected Showcase viewport");

  // Give the DOM path the exact public ID selector before starting the clock.
  const targets = Array.from({length: endRow}, (_, index) => {
    const id = String((3n << 32n) | (BigInt(index + 2) << 3n) | 4n);
    return {index, id, selector: `[data-gpui-id="${id}"]`};
  });
  const direct = target => api.inspectTableCell(target.index, "status");
  const dom = target => api.inspect(canvas.querySelector(target.selector).dataset.gpuiId);
  for (const target of targets) {
    const snapshot = direct(target);
    if (snapshot?.id !== target.id || snapshot.role !== "cell" ||
        JSON.stringify(snapshot) !== JSON.stringify(dom(target)))
      throw Error("inspection mismatch at row " + target.index);
  }

  const passes = 128, lookupsPerBlock = targets.length * passes;
  const result = {variant: runtime.meta.variant, rows: targets.length,
                  lookupsPerBlock, direct: [], dom: []};
  function time(lookup) {
    const start = performance.now();
    for (let pass = 0; pass < passes; ++pass) {
      for (const target of targets) {
        if (lookup(target).id !== target.id) throw Error("wrong cell");
      }
    }
    const elapsed = performance.now() - start;
    if (!(elapsed > 0)) throw Error("invalid interval");
    return elapsed * 1000 / lookupsPerBlock;
  }
  // Exclude two warmup pairs. Reverse the initial order on alternate pages.
  for (let block = -2; block < 12; ++block) {
    const order = (run + block) % 2 ? [dom, direct] : [direct, dom];
    for (const lookup of order) {
      const value = time(lookup);
      if (block >= 0) result[lookup.name].push(value);
    }
  }
  return result;
}"""


def measure(site):
    class Handler(make_handler(str(site), "/gpui-c/")):
        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            url = f"http://127.0.0.1:{server.server_port}/gpui-c/showcase/"
            browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
            result = dict(chromium=browser.version, unit="us/lookup", runs=[])
            for run in range(4):
                for target, expected in (("scalar", "scalar"), ("auto", "simd128")):
                    page = browser.new_page(viewport={"width": 1360, "height": 900})
                    page.goto(f"{url}?variant={target}#scene=table")
                    page.wait_for_function("()=>window.__gpuiDocs?.instance?.sceneId === 3")
                    sample = page.evaluate(PROBE, run)
                    if sample["variant"] != expected:
                        raise RuntimeError(f"expected {expected} runtime")
                    result["runs"].append(sample)
                    page.close()
            browser.close()
            return result
        finally:
            server.shutdown()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("site", type=Path)
    print(json.dumps(measure(parser.parse_args().site), indent=2))
