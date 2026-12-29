"""Alternate trusted release-gsap binaries, isolating Xvfb and client affinity."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import statistics
import subprocess

from bench_agent_x11 import validate

COLUMNS = ("renderNs", "xlibNs", "submitNs", "postSubmitNs", "threadNs", "imageBytes",
           "denseNs", "repeatNs", "repeatBytes")


def run(binary, server, client):
    log = subprocess.check_output(
        ["taskset", "-c", str(server), "xvfb-run", "-a", "-s", "-screen 0 1024x768x24",
         "taskset", "-c", str(client), str(binary)], timeout=30, text=True)

    def rows(label, size):
        table = [list(map(int, line.split()[1:])) for line in log.splitlines() if line.startswith(label + " ")]
        if len(table) != 100 or any(len(row) != size for row in table):
            raise ValueError(f"Invalid {label} output")
        return table

    samples = [a + b for a, b in zip(rows("x11_stage", 6), rows("x11_control", 3), strict=True)]
    for render, xlib, submit, post, cpu, payload, dense, repeat, identical in samples:
        if (min(render, xlib, post, cpu, payload, dense, repeat) <= 0 or render + xlib > submit
                or max(payload, identical) > 180 * 240 * 4):
            raise ValueError("Invalid timing or image payload")
    return samples


def summarize(runs):
    columns = {key: [row[i] for run in runs for row in run] for i, key in enumerate(COLUMNS)}
    columns["observedNs"] = [a + b for a, b in zip(columns["submitNs"], columns["postSubmitNs"], strict=True)]
    return {key: {"median": statistics.median(values), "p95": sorted(values)[(95 * len(values) + 99) // 100 - 1]}
            for key, values in columns.items()}


def measure(baseline, server, client):
    if server == client or not {server, client} <= os.sched_getaffinity(0):
        raise ValueError("Choose two distinct available CPUs")
    current = Path(__file__).resolve().parents[1] / "build/release-gsap/bench_x11_stages"
    binaries = {"baseline": baseline.resolve(), "current": current}
    for binary in binaries.values():
        validate(binary)
    records = {key: dict(binarySha256=hashlib.sha256(path.read_bytes()).hexdigest(), runs=[])
               for key, path in binaries.items()}
    for i in range(16):
        for name in (reversed(binaries) if i % 2 else binaries):
            records[name]["runs"].append(run(binaries[name], server, client))
    for record in records.values():
        record["summary"] = summarize(record["runs"])
    return dict(clientCPU=client, serverCPU=server, columns=COLUMNS,
                fixture="Sixteen pairs alternating baseline first and current first. 180x240 software window on Xvfb 24-bit.",
                scope="8 warmups then 100 checkbox flips per run. Render and XPutImage + XFlush are within submit. "
                      "Thread CPU spans submission. Post-submit includes validation and XGetImage polling. "
                      "Image bytes exclude protocol overhead. Dense and repeat times are separate direct present calls "
                      "after the checkbox loop. Pooled median and nearest-rank p95.", **records)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("baseline", type=Path, help="Trusted instrumented prior bench_x11_stages executable")
    parser.add_argument("--server", type=int, default=3)
    parser.add_argument("--client", type=int, default=2)
    args = parser.parse_args()
    print(json.dumps(measure(args.baseline, args.server, args.client), separators=(",", ":")))
