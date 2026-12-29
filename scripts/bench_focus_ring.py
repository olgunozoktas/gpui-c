"""Run the same C fixture against two trusted Release static archives on Linux."""
import hashlib
import json
import os
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile


def measure(archives):
    cpu = min(os.sched_getaffinity(0))
    pairs = 20
    result = dict(cpu=cpu, pairs=pairs, compiler=subprocess.check_output(
        ["gcc", "-dumpfullversion"], text=True).strip(), unit="thread CPU ns per rebuild and current lookup",
        workload="256 warmup frames, then alternate ascending and descending IDs. Target is size/2.")
    with tempfile.TemporaryDirectory() as tmp:
        for key, archive in archives.items():
            subprocess.run(["gcc", "-std=c2x", "-O3", "-Iinclude", "-Wl,--gc-sections",
                            "benchmarks/bench_focus_ring.c", archive, "-lm", "-o", f"{tmp}/{key}"], check=True)
            result[key] = dict(archiveSha256=hashlib.sha256(archive.read_bytes()).hexdigest(), sizes={})
        for pair in range(pairs):
            for key in reversed(archives) if pair % 2 else archives:
                rows = subprocess.check_output(["taskset", "-c", str(cpu), f"{tmp}/{key}"], text=True).splitlines()
                if len(rows) != 3:
                    raise ValueError(rows)
                for size, row in zip((16, 64, 256), rows, strict=True):
                    n, frames, hits, duration = map(int, row.split())
                    if n != size or frames * n != 2097152 or duration <= 0 or hits != (frames if key == "current" else 0):
                        raise ValueError((key, row))
                    stats = result[key]["sizes"].setdefault(n, dict(frames=frames, hits=hits, samples=[]))
                    stats["samples"].append(duration / frames)
        for key in archives:
            for stats in result[key]["sizes"].values():
                values = stats["samples"]
                stats.update(median=statistics.median(values), p95=sorted(values)[18])
    return result


if __name__ == "__main__":
    print(json.dumps(measure(dict(baseline=Path(sys.argv[1]), current=Path(sys.argv[2]))), indent=2))
