"""Run on a single core with taskset -c 2 python3 scripts/bench_agent_patch.py."""
from pathlib import Path
from statistics import median
import json
import math
import subprocess

root = Path(__file__).resolve().parents[1]
runs = []
for i in range(4):
    for mode in (["patch", "full"] if i % 2 else ["full", "patch"]):
        command = ["scripts/bench_agent_scale.sh", "build/release", mode]
        result = json.loads(subprocess.check_output(command, cwd=root))
        if result["patch"] != (mode == "patch") or result["final_revision"] != 9:
            raise RuntimeError("Unexpected workload or revision")
        runs.append(result)

summary = {}
for mode in ("full", "patch"):
    rows = [r for r in runs if r["patch"] == (mode == "patch")]
    stats = summary[mode] = {}
    for j, phase in enumerate(("unchanged", "updated")):
        values = sorted(pair[j] for row in rows for pair in row["warm_ms"])
        stats[phase] = {"p50_ms": median(values), "p95_ms": values[math.ceil(.95*len(values))-1]}
    for phase in ("initial", "shrunk"):
        stats[phase+"_ms"] = median(r["frame_ms"][phase] for r in rows)
    for key in ("stable_peak_kib", "mixed_lookup_ns_per_query"):
        stats[key] = median(r[key] for r in rows)
print(json.dumps({"warm_columns": ["unchanged", "updated"], "summary": summary, "runs": runs}, indent=2))
