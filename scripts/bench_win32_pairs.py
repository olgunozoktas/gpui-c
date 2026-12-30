"""Compare two test_account_win32 executables in an existing private Xvfb and Wine prefix."""
import argparse
import hashlib
import json
import os
from pathlib import Path
from statistics import median
import subprocess

SIZES = ((390, 640), (1120, 760))
LABELS = ("baseline", "candidate")


def validate(rows):
    if not isinstance(rows, list) or len(rows) != len(SIZES):
        raise ValueError("Expected two Win32 viewports")
    for row, (width, height) in zip(rows, SIZES):
        expected = dict(width=width, height=height, warmups=12)
        if not isinstance(row, dict) or row.keys() != expected.keys() | {"tab_to_gdi_ns"}:
            raise ValueError("Unexpected Win32 benchmark fields")
        if any(type(row[k]) is not int or row[k] != v for k, v in expected.items()):
            raise ValueError(f"Expected {width}x{height} with 12 warmups")
        times = row["tab_to_gdi_ns"]
        if (not isinstance(times, list) or len(times) != 102
                or any(type(ns) is not int or ns <= 0 for ns in times)):
            raise ValueError("Expected 102 positive integer Tab durations in ns")
    return rows


def summarize(runs, index):
    result = {}
    for label in LABELS:
        samples = [run[label][index]["tab_to_gdi_ns"] for run in runs]
        pooled = sorted(ns for sample in samples for ns in sample)
        result[label] = dict(count=len(pooled), median_ns=median(pooled),
                             p95_ns=pooled[(95 * len(pooled) - 1) // 100],
                             run_medians_ns=list(map(median, samples)))
    before, after = (result[label]["run_medians_ns"] for label in LABELS)
    deltas = [b - a for a, b in zip(before, after)]
    result["paired_median_wins"] = dict(baseline=sum(d > 0 for d in deltas),
                                        candidate=sum(d < 0 for d in deltas),
                                        ties=deltas.count(0))
    result["candidate_minus_baseline_ns"] = deltas
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for label in LABELS:
        parser.add_argument(label, type=Path)
    parser.add_argument("--cpu", type=int, required=True)
    parser.add_argument("--pairs", type=int, default=8)
    args = parser.parse_args()
    if args.pairs < 1 or args.cpu < 0:
        parser.error("Specify a positive pair count and a nonnegative CPU number")
    if not os.environ.get("WINELOADER") or not os.environ.get("DISPLAY"):
        parser.error("Set WINELOADER and run inside a private Xvfb display")

    binaries = {label: getattr(args, label).resolve(strict=True) for label in LABELS}
    hashes = {label: hashlib.sha256(path.read_bytes()).hexdigest() for label, path in binaries.items()}
    command = ["taskset", "-c", str(args.cpu), os.environ["WINELOADER"]]
    runs = []
    for i in range(args.pairs):
        order = LABELS if i % 2 == 0 else LABELS[::-1]
        run = dict(order=order)
        for label in order:
            output = subprocess.check_output([*command, binaries[label], "--bench"], timeout=90)
            run[label] = validate(json.loads(output))
        runs.append(run)
    summary = {f"{w}x{h}": summarize(runs, i) for i, (w, h) in enumerate(SIZES)}
    report = dict(cpu=args.cpu, pairs=args.pairs, binary_sha256=hashes,
                  scope="Wine on Xvfb, synthetic Tab through GDI submission, excluding scanout",
                  statistics="Pooled median and nearest-rank p95. Lower process median wins each pair.",
                  summary=summary, runs=runs)
    print(json.dumps(report, separators=(",", ":")))


if __name__ == "__main__":
    main()
