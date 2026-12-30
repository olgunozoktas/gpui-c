"""Compare trusted radio events against the saved a8bb94a ui-kit directory."""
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


KIT = Path(__file__).resolve().parents[1] / "ui-kit"
PINS = {
    "scales.js": "c85657e78d047ebc767f4b82f4354ef48e28460ec90984af27554380ba481312",
    "agent.js": "d1d33a00f79d5803a8d877bb9da4a60d51910c157037bc35800b89aaec2ffb1f",
}
WARMUPS, SAMPLES = 20, 300
PATH = (2, 3, 4, 5, 4, 3, 2, 1, 2, 1)

SETUP = """async () => {
  if (!crossOriginIsolated) throw Error("Expected COOP and COEP");
  const {mountRating} = await import("./scales.js");
  const host = document.querySelector("main");
  const callbacks = [];
  const rating = mountRating(host, {value:1, onChange:state => callbacks.push(state.value)});
  const {root} = rating;
  const group = root.querySelector('[role="radiogroup"]');
  const radios = [...group.querySelectorAll('input[type="radio"]')];
  const ids = radios.map(el => el.dataset.gpuiId);
  const names = ["Poor", "Fair", "Good", "Very good", "Excellent"];
  if (new Set(ids).size !== 5 || !ids.every(Boolean)) throw Error("Invalid radio IDs");
  await document.fonts.ready;
  radios[0].focus();
  const centers = radios.map(el => {
    const r = el.getBoundingClientRect();
    const x = r.x + r.width/2, y = r.y + r.height/2;
    if (document.elementFromPoint(x,y) !== el) throw Error("Obscured radio");
    return [x,y];
  });
  const events = [];
  for (const type of ["click","input","change"]) {
    let start, captured;
    document.addEventListener(type, e => {
      captured = e;
      start = performance.now();
    }, true);
    document.addEventListener(type, e => {
      const elapsed = performance.now() - start;
      events.push({type, elapsed, trusted:e.isTrusted && captured === e, target:e.target});
    });
  }
  const state = el => JSON.parse(el.dataset.gpuiState);
  window.finish = value => {
    const target = radios[value-1];
    if (events.map(e => e.type).join() !== "click,input,change" ||
        events.some(e => !e.trusted || e.target !== target) ||
        callbacks.length !== 1 || callbacks[0] !== value)
      throw Error("Incorrect trusted event sequence or callback count: " +
        JSON.stringify([events.map(e => [e.type,e.trusted]), callbacks]));
    if (document.activeElement !== target || state(root).value !== value ||
        state(group).index !== value-1 || group.dataset.gpuiAction !== "select" ||
        root.querySelector("output").value !== value + " / 5" ||
        root.querySelector('[data-gpui-part="caption"]').textContent !== names[value-1])
      throw Error("Wrong rating, focus, caption or group metadata");
    radios.forEach((el,i) => {
      const checked = i === value-1;
      const info = rating.inspect(ids[i]);
      if (el.checked !== checked || state(el).checked !== checked ||
          el.dataset.gpuiId !== ids[i] || el.dataset.gpuiAction !== "select" ||
          el.closest("label").classList.contains("gk-filled") !== (i < value) ||
          info?.checked !== checked || info.focused !== checked || info.value !== i+1 || info.disabled)
        throw Error("Radio metadata or star fill mismatch");
    });
    const result = Object.fromEntries(events.map(e => [e.type, e.elapsed * 1000]));
    result.callbacks = callbacks.length;
    events.length = callbacks.length = 0;
    return result;
  };
  return centers;
}"""


def prepare(root, source, version):
    dest = root / version
    dest.mkdir()
    hashes, sizes = {}, {}
    extra = ("rating.js", "range-slider.js", "scale-base.js") if version == "after" else ()
    for name in (*PINS, "kit.css", "scales.css", *extra):
        data = (source / name).read_bytes()
        hashes[name] = hashlib.sha256(data).hexdigest()
        if version == "before" and name in PINS and hashes[name] != PINS[name]:
            raise ValueError("Expected a8bb94a baseline for " + name)
        sizes[name] = len(data)
        (dest / name).write_bytes(data)
    (dest / "index.html").write_text(
        '<!doctype html><link rel="stylesheet" href="kit.css"><link rel="stylesheet" href="scales.css">'
        '<main class="gk" style="width:760px"></main>')
    return dict(sha256=hashes, bytes=sizes, samples_us={}, summary_us={}, counts={})


def compare(browser, port, results):
    pages, centers, errors = {}, {}, []
    for version in results:
        page = pages[version] = browser.new_page(viewport=VIEWPORT)
        page.on("pageerror", lambda error: errors.append(str(error)))
        page.goto(f"http://127.0.0.1:{port}/{version}/")
        centers[version] = page.evaluate(SETUP)
    for method in ("mouse", "keyboard"):
        for row in results.values():
            row["samples_us"][method] = []
            row["counts"][method] = dict(click=0, input=0, change=0, callbacks=0)
        previous = 1
        for i in range(WARMUPS + SAMPLES):
            value = PATH[i % len(PATH)]
            # Reverse the starting build each cycle to balance every destination.
            for version in reversed(pages) if (i + i // len(PATH)) % 2 else pages:
                page = pages[version]
                if method == "mouse":
                    page.mouse.click(*centers[version][value-1])
                else:
                    page.keyboard.press("ArrowRight" if value > previous else "ArrowLeft")
                event = page.evaluate("value => window.finish(value)", value)
                if i >= WARMUPS:
                    row = results[version]
                    counts = row["counts"][method]
                    counts["callbacks"] += event.pop("callbacks")
                    for key in event:
                        counts[key] += 1
                    row["samples_us"][method].append(round(sum(event.values()), 4))
            previous = value
        for row in results.values():
            values = sorted(row["samples_us"][method])
            row["summary_us"][method] = dict(median=statistics.median(values),
                                             p95=values[math.ceil(.95 * len(values))-1])
    if errors:
        raise RuntimeError(errors)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline_dir", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp, sync_playwright() as pw:
        results = {v: prepare(Path(tmp), directory, v)
                   for v, directory in (("before", args.baseline_dir), ("after", KIT))}
        handler = partial(IsolatedHandler, directory=tmp)
        with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server:
            threading.Thread(target=server.serve_forever, daemon=True).start()
            try:
                browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
                compare(browser, server.server_port, results)
                print(json.dumps({
                    "platform": platform.platform(), "chromium": browser.version, "viewport": VIEWPORT,
                    "baseline": "a8bb94a", "warmups": WARMUPS, "samples": SAMPLES, "path": PATH,
                    "scope": "Cross-origin isolated headless Chromium. Alternate paired build order "
                             "per interaction and reverse starting order each cycle. Mouse clicks then left/right arrows from rating 1. "
                             "Microseconds per selection, sum of document capture-to-bubble intervals "
                             "for trusted radio click, input and change events. Includes callback and "
                             "work inside those intervals. Excludes automation, pointer and key event "
                             "delivery, gaps between events, subsequent deferred work, validation "
                             "and paint. Median and nearest-rank p95 of individual sums.",
                    "results": results,
                }, separators=(",", ":")))
                browser.close()
            finally:
                server.shutdown()
