"""Linux: taskset -c 2 python3 scripts/bench_agent_range.py after a release build."""
from pathlib import Path
import json
import math
import platform
import statistics
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
positions = {"front": 0, "middle": 500000, "near": 989000, "tail": 990000}
runs = []
# Start each position first twice and reverse the order within pairs.
for trial in range(8):
    order = list(positions)
    start = trial % len(order)
    for position in order[start:] + order[:start]:
        modes = ["rebuild", "range"] if trial % 2 == 0 else ["range", "rebuild"]
        for mode in modes:
            row = json.loads(subprocess.check_output(
                ["scripts/bench_agent_scale.sh", "build/release", mode, position], cwd=root))
            first = positions[position]
            if (row["first"] != first or row["range"] != (mode == "range") or
                    row["moved"] != 990000 - first or row["final_revision"] != 9 or
                    not row["patch"] or row["removed"] != 10000):
                raise RuntimeError("Unexpected workload or revision")
            runs.append(dict(trial=trial, position=position, mode=mode, **row))
        print(f"Verified pair {trial + 1}/8 {position}", file=sys.stderr, flush=True)

summary = {}
for position in positions:
    group = summary[position] = {}
    times = {}
    for mode in ("rebuild", "range"):
        samples = [r for r in runs if r["position"] == position and r["mode"] == mode]
        times[mode] = [r["frame_ms"]["shrunk"] for r in samples]
        ordered = sorted(times[mode])
        stats = group[mode] = {"p50_ms": statistics.median(ordered),
                              "p95_ms": ordered[math.ceil(.95 * len(ordered))-1]}
        for key in ("before_kib", "after_kib", "minor_faults", "major_faults", "following_patch_ms"):
            stats[key] = statistics.median(r[key] for r in samples)
    group["paired_ratio"] = statistics.median(a/b for a, b in zip(times["rebuild"], times["range"]))
print(json.dumps({"platform": platform.platform(), "summary": summary, "runs": runs}, indent=2))
