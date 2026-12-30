"""Trace Saved first-open renderer thread CPU separately from uninstrumented trials."""
import argparse
import json
from pathlib import Path
import shutil
import time

from playwright.sync_api import sync_playwright
from bench_saved_open import FIXTURES, OPEN, measure, stats

START, END = "saved-trial-start", "saved-trial-end"


def marked_trial():
    trial = OPEN
    for name, anchor in ((START, "const start = performance.now();"),
                         (END, "const elapsed = performance.now() - start;")):
        if trial.count(anchor) != 1:
            raise ValueError("Review Saved trial boundaries")
        trial = trial.replace(anchor, f'performance.mark("{name}");\n    ' + anchor)
    return trial


def attach(results, args, events):
    events.sort(key=lambda event: event["ts"])
    marks = iter(events)
    if len(events) != 2 * len(results) * len(FIXTURES) * (args.samples + args.warmups):
        raise ValueError("Missing or extra timing marks")
    for i in range(-args.warmups, args.samples):
        for fixture in reversed(FIXTURES) if (i // 2) % 2 else FIXTURES:
            for name in reversed(results) if i % 2 else results:
                start, end = next(marks), next(marks)
                if (start["name"] != START or end["name"] != END or
                        any(start[k] != end[k] for k in ("pid", "tid"))):
                    raise ValueError("Mismatched renderer marks")
                cpu = (end["tts"] - start["tts"]) / 1000
                wall = (end["ts"] - start["ts"]) / 1000
                if cpu <= 0 or wall <= 0:
                    raise ValueError("No thread clock available")
                if i >= 0:
                    row = results[name][fixture]
                    row.setdefault("thread_ms", []).append(cpu)
                    row.setdefault("wall_ms", []).append(wall)
    for result in results.values():
        for fixture in FIXTURES:
            row = result[fixture]
            row["thread"] = stats(row["thread_ms"])
            row["wall"] = stats(row["wall_ms"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--samples", type=int, default=30)
    parser.add_argument("--warmups", type=int, default=4)
    args = parser.parse_args()
    if args.samples < 2 or args.warmups < 0:
        parser.error("Expected two or more samples and nonnegative warmups")
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        session = browser.new_browser_cdp_session()
        events, completed = [], []
        session.on("Tracing.dataCollected", lambda batch: events.extend(
            e for e in batch["value"] if e["name"] in (START, END)))
        session.on("Tracing.tracingComplete", lambda event: completed.append(event))
        session.send("Tracing.start", {"categories": "-*,blink.user_timing", "transferMode": "ReportEvents"})
        results = measure(browser, dict(baseline=args.baseline, candidate=args.candidate), args, marked_trial())
        session.send("Tracing.end")
        deadline = time.monotonic() + 15
        while not completed and time.monotonic() < deadline:
            session.send("Browser.getVersion")
            time.sleep(.01)
        if not completed or completed[0].get("dataLossOccurred"):
            raise RuntimeError("Incomplete Chromium trace")
        attach(results, args, events)
        print(json.dumps(dict(chromium=browser.version, samples=args.samples, warmups=args.warmups,
            scope="Separate instrumented bench_saved_open run. Trace tts measures renderer thread CPU, "
                  "ts measures wall time including scheduling. Includes timing probes. Excludes paint.",
            results=results), indent=2))
        browser.close()


if __name__ == "__main__":
    main()
