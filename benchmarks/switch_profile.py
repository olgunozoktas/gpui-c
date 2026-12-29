"""Profile switch redraws on one Linux CPU. See BENCHMARKS.md for prerequisites."""
import argparse
import json
import math
import os
from pathlib import Path
from statistics import median
import subprocess

from build_switch_probe import REVISIONS, ROOT

WORKER = ROOT / "benchmarks/switch_worker.mjs"
N = 24


def environment(cpu):
    cpu_name = next(line.split(":",1)[1].strip() for line in Path("/proc/cpuinfo").read_text().splitlines()
                    if line.startswith("model name"))
    return dict(cpu=cpu_name, logical_cpu=cpu, node=subprocess.check_output(["node","-v"],text=True).strip())


def collect(directory, cpu):
    raw = directory / "raw"
    raw.mkdir()
    (raw / "environment.json").write_text(json.dumps(environment(cpu)))
    for name, _, ref in REVISIONS:
        for variant in ("scalar", "simd128"):
            data = subprocess.check_output(
                ["git", "show", f"{ref}:wasm/gpui-c-{variant}.wasm"], cwd=ROOT)
            (directory / f"{name}-{variant}.wasm").write_bytes(data)
    for i in range(N):
        with (raw / f"{i}.json").open("wb") as output:
            subprocess.run(["taskset", "-c", str(cpu), "node", WORKER, directory, str(i)],
                           stdout=output, check=True)


def values(run, metric):
    if metric == "idle":
        return run["idle"]
    if metric.startswith("cold_"):
        return [run["cold"][("cold_module","cold_setup","cold_draw").index(metric)]]
    column = ("step","prepare","render","switch_loop").index(metric)
    return [frame[column] for frame in run["frames"]]


def summarize(processes, variant, metric):
    old, new = "old-" + variant, "new-" + variant
    pairs, ratios = [], []
    for p in processes:
        pair = []
        for name in (old,new):
            samples = values(p["runs"][name],metric)
            if not all(math.isfinite(x) and x > 0 for x in samples):
                raise ValueError(f"Invalid {metric} sample for {name}")
            pair.append((median(samples), sorted(samples)[math.ceil(.95*len(samples))-1]))
        pairs.append(pair)
        ratios.append(100*(pair[1][0]/pair[0][0]-1))
    by_order = [median(r for p,r in zip(processes,ratios)
                       if (p["order"].index(old)<p["order"].index(new)) == first)
                for first in (True,False)]
    return dict(medians_us=[median(pair[i][0] for pair in pairs) for i in (0,1)],
                median_p95_us=[median(pair[i][1] for pair in pairs) for i in (0,1)],
                paired_change_pct=median(ratios),
                interval_pct=[sorted(ratios)[6], sorted(ratios)[17]],
                old_first_new_first_pct=by_order, faster_pairs=sum(x<0 for x in ratios))


def report(directory):
    rows = [json.loads((directory / "raw" / f"{i}.json").read_text()) for i in range(N)]
    for name in rows[0]["runs"]:
        for position in range(6):
            if sum(row["order"][position] == name for row in rows) != N//6:
                raise ValueError("Unbalanced process order")
    for row in rows:
        if row["fingerprints"] != rows[0]["fingerprints"]:
            raise ValueError("Framebuffer sequence changed between processes")
        for name, run in row["runs"].items():
            if run["hash"] != rows[0]["runs"][name]["hash"]:
                raise ValueError("Binary changed during run")
            if len(run["frames"]) != 128 or len(run["idle"]) != 8:
                raise ValueError("Incomplete process record")
    results = {}
    for variant in ("scalar","simd128","probe"):
        metrics = ["switch_loop"] if variant=="probe" else [
            "step","prepare","render","idle","cold_module","cold_setup","cold_draw"]
        results[variant] = {key:summarize(rows,variant,key) for key in metrics}
    environment = json.loads((directory / "raw/environment.json").read_text())
    return dict(**environment,
                revisions=[list(rev) for rev in REVISIONS], viewport=[760,320], scene=102,
                methodology="24 sequential processes, rotated and reversed order. 20 parity frames, 100 warmups, 8 alternating blocks of 4 warmups and 16 draws. Times in microseconds. Idle samples average 128 calls. Intervals use 7th and 18th ordered paired process changes (97.73% nominal coverage).",
                frame_columns=["step","prepare","render","switch_loop (probes only)"],
                cold_columns=["compile_and_instantiate","create_and_configure","first_draw"],
                summary=results, processes=rows)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory",type=Path)
    parser.add_argument("--cpu",type=int,default=2)
    parser.add_argument("--summarize-only",action="store_true")
    args = parser.parse_args()
    if not args.summarize_only:
        if args.cpu not in os.sched_getaffinity(0):
            parser.error("Select an available logical CPU")
        collect(args.directory,args.cpu)
    print(json.dumps(report(args.directory),allow_nan=False,separators=(",",":")))
