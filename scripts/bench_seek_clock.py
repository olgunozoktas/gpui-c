"""Compare GPUI-C seek timing resolution on local WebAssembly builds."""
import argparse
import base64
import hashlib
import json
from pathlib import Path
import shutil
import statistics
import sys

from playwright.sync_api import sync_playwright

# Standalone, unisolated Chromium clock plus a clock rounded down to 1 ms.
RUN = """async modules => {
  const results = {};
  const clock = {coarse:false};
  const env = {now_ms() {
    const ms = performance.now();
    return clock.coarse ? Math.floor(ms) : ms;
  }};
  const instances = [];
  for (const encoded of modules) {
    const bytes = Uint8Array.from(atob(encoded), c => c.charCodeAt(0));
    const {instance} = await WebAssembly.instantiate(bytes, {env});
    const ex = instance.exports;
    if (ex.gpui_wasm_self_test() !== 0) throw Error("Self-test failed");
    instances.push(ex);
  }
  for (const mode of ["browser","floor_ms"]) {
    clock.coarse = mode === "floor_ms";
    const rows = results[mode] = modules.map(() => []);
    for (let round = -8; round < 64; round++) {
      for (let j = 0; j < instances.length; j++) {
        const i = (j + round + 8) % instances.length;
        const value = instances[i].gpui_wasm_bench_vlist_us(200000);
        if (!Number.isFinite(value)) throw Error("Non-finite sample");
        if (round >= 0) rows[i].push(value);
      }
    }
  }
  return results;
}"""


def run(paths):
    report = dict(rows=200000, warmup=8, samples=64, order="rotating",
                  unit="us per seek", variants={}, seeksPerPass=4000)
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        report["chromium"] = browser.version
        for variant in ("scalar", "simd128"):
            modules = [(path / f"gpui-c-{variant}.wasm").read_bytes() for path in paths]
            page = browser.new_page()
            results = page.evaluate(RUN, [base64.b64encode(m).decode() for m in modules])
            page.close()
            report["variants"][variant] = dict(
                sha256=[hashlib.sha256(m).hexdigest() for m in modules],
                bytes=list(map(len, modules)), timings=results)
            for mode, batches in results.items():
                for index, times in enumerate(batches):
                    valid = [t for t in times if t > 0]
                    print(variant, mode, index, "rejected", len(times) - len(valid),
                          "median", statistics.median(valid) if valid else None, file=sys.stderr)
        browser.close()
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("packages", nargs="+", type=Path)
    parser.add_argument("--passes", nargs="+", type=int, help="Pass count for each package in order")
    args = parser.parse_args()
    if args.passes and (len(args.passes) != len(args.packages) or any(n < 1 for n in args.passes)):
        parser.error("Supply one positive pass count per package")
    report = run(args.packages)
    if args.passes:
        report["passes"] = args.passes
        if 64 in args.passes:
            report["selectedPasses"] = 64
    print(json.dumps(report, separators=(",", ":")))
