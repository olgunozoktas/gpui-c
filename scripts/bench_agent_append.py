"""Linux: taskset -c 2 python3 scripts/bench_agent_append.py after a release build."""
from pathlib import Path
import json
import math
import platform
import statistics
import subprocess

binary = Path(__file__).resolve().parents[1] / "build/release/bench_agent_append"
cases = [("full", "reuse"), ("append", "reuse"), ("full", "fresh"), ("append", "fresh")]
runs = []
for trial in range(8):
    offset = trial % len(cases)
    order = cases[offset:] + cases[:offset]
    if trial >= 4:
        order.reverse()
    for mode, keys in order:
        result = json.loads(subprocess.check_output([binary, mode, keys]))
        if (result["mode"], result["keys"]) != (mode, keys):
            raise ValueError("Unexpected workload")
        runs.append(dict(trial=trial, **result))

summary = {}
for mode, keys in cases:
    samples = [r for r in runs if (r["mode"], r["keys"]) == (mode, keys)]
    times = sorted(r["refill_ms"] for r in samples)
    stats = {"p50_ms": statistics.median(times), "p95_ms": times[math.ceil(.95 * len(times))-1]}
    for key in ("before_kib", "after_kib", "minor_faults", "major_faults", "next_ms"):
        stats[key] = statistics.median(r[key] for r in samples)
    summary[mode + "_" + keys] = stats
print(json.dumps({"platform": platform.platform(), "summary": summary, "runs": runs}, indent=2))
