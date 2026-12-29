"""Measure consecutive X11 full images with a balanced three-build order."""
import argparse
import hashlib
from itertools import permutations
import json
import os
from pathlib import Path
from statistics import median
import subprocess

from bench_agent_x11 import validate

SIZES = ("180x240", "800x450")
FIELDS = ("prepareNs", "xlibNs", "presentNs", "threadNs")
FRAMES = 64


def run(binary, server, client):
    text = subprocess.check_output(
        ["taskset", "-c", str(server), "xvfb-run", "-a", "-s", "-screen 0 1024x768x24",
         "taskset", "-c", str(client), str(binary)], timeout=30, text=True)
    lines = iter(text.splitlines())
    result = {}
    for size in SIZES:
        label, w, h, wall, drain, verify = next(lines).split()
        if label != "burst" or f"{w}x{h}" != size or min(int(wall), int(drain), int(verify)) <= 0:
            raise ValueError("Invalid burst")
        frames = []
        for _ in range(FRAMES):
            label, *fields = next(lines).split()
            prepare, xlib, present, cpu = map(int, fields)
            if label != "frame" or min(prepare, xlib, cpu) <= 0 or prepare + xlib > present:
                raise ValueError("Invalid presentation sample")
            frames.append([prepare, xlib, present, cpu])
        if sum(t[2] for t in frames) > int(wall):
            raise ValueError("Inconsistent burst duration")
        result[size] = dict(submitNs=int(wall), drainNs=int(drain), verifyNs=int(verify), frames=frames)
    if next(lines, None) is not None:
        raise ValueError("Unexpected extra results")
    return result


def summary(runs, size):
    bursts = [run[size] for run in runs]
    values = {field: [row[i] for burst in bursts for row in burst["frames"]]
              for i, field in enumerate(FIELDS)}
    values["drainedNsPerFrame"] = [(b["submitNs"] + b["drainNs"]) / FRAMES for b in bursts]
    return {key: dict(median=median(samples), p95=sorted(samples)[(95 * len(samples) + 99) // 100 - 1])
            for key, samples in values.items()}


def measure(original, rows, server, client):
    if server == client or not {server, client} <= os.sched_getaffinity(0):
        raise ValueError("Choose distinct available CPUs")
    current = Path(__file__).resolve().parents[1] / "build/release-gsap/bench_x11_motion"
    paths = {"original": original.resolve(), "rows": rows.resolve(), "candidate": current}
    for path in paths.values():
        validate(path)
    builds = {name: dict(sha256=hashlib.sha256(path.read_bytes()).hexdigest(), runs=[])
              for name, path in paths.items()}
    if len({entry["sha256"] for entry in builds.values()}) != 3:
        raise ValueError("Supply three distinct builds")
    order = list(permutations(paths)) * 2
    for sequence in order:
        for name in sequence:
            builds[name]["runs"].append(run(paths[name], server, client))
    for entry in builds.values():
        entry["summary"] = {size: summary(entry["runs"], size) for size in SIZES}
    return dict(clientCPU=client, serverCPU=server, order=order, columns=FIELDS, builds=builds,
                scope="Xvfb 24-bit. Each size has 8 warmups then 64 consecutive changing frames. "
                      "Preparation includes comparison and conversion up to the first XPutImage. "
                      "Xlib calls and preparation are inside presentation. Thread CPU covers presentation. "
                      "Drain uses XSync on the sender. Independent full RGB verification follows the drain. "
                      "Pooled median and nearest-rank p95. Drained time per frame uses 12 burst averages.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("original", type=Path, help="Trusted 1f315bd executable with this benchmark")
    parser.add_argument("rows", type=Path, help="Trusted 9daba17 executable with this benchmark")
    parser.add_argument("--server", type=int, default=3)
    parser.add_argument("--client", type=int, default=2)
    args = parser.parse_args()
    print(json.dumps(measure(args.original, args.rows, args.server, args.client), separators=(",", ":")))
