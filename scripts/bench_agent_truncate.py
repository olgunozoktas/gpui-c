"""Linux, pinned core. Build release/bench_agent before invoking this script."""
import json
import math
import platform
import statistics
import subprocess
from pathlib import Path

root = Path(__file__).resolve().parents[1]
modes = ["patch", "truncate", "middle", "full"]
# Each mode visits every order position twice, with reversed order in round two.
trials = []
for i in range(8):
    order = modes[i % 4:] + modes[:i % 4]
    if i >= 4:
        order.reverse()
    for mode in order:
        result = json.loads(subprocess.check_output(
            ["scripts/bench_agent_scale.sh", "build/release", mode], cwd=root))
        if result["patch"] != (mode != "full") or result["final_revision"] != 9:
            raise RuntimeError("Wrong benchmark phase or revision")
        trials.append(dict(pair=i, mode=mode, **result))

summary = {}
for mode in modes:
    runs = [r for r in trials if r["mode"] == mode]
    values = sorted(r["frame_ms"]["shrunk"] for r in runs)
    stats = {"p50_ms": statistics.median(values),
             "p95_ms": values[math.ceil(len(values)*0.95)-1]}
    for key in ("paint_ms", "outside_paint_ms", "minor_faults", "major_faults",
                "before_kib", "after_kib", "following_patch_ms", "map_clear_ms", "map_rebuild_ms"):
        stats[key] = statistics.median(r[key] for r in runs)
    summary[mode] = stats
print(json.dumps({"platform": platform.platform(), "summary": summary, "runs": trials}, indent=2))
