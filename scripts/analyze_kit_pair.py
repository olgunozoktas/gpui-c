"""Matched whole-session bootstrap for portable browser components."""
import random
import statistics

from analyze_dialog_matrix import summary
from paired_kit import GROUPS, SIDES


def analyze_pair(data,stages,peak,heaps,parts):
    count, n = data["sessions"], data["samples"]
    if count < 6 or count%2 or n < 4:
        raise ValueError("Use complete paired sessions")
    index = {}
    for row in data["trials"]:
        key = row["width"],row["size"],row["side"],row["session"]
        metrics = row["metrics"]
        if key in index or row["peak"] != peak or set(metrics) != set(stages):
            raise ValueError("Duplicate trial or incomplete workload")
        if any(len(v) != n or min(v)<0 for v in metrics.values()):
            raise ValueError("Invalid timing sample")
        if any(total+len(parts)//2 < sum(values) for total,*values in
               zip(metrics["combined"],*(metrics[k] for k in parts),strict=True)):
            raise ValueError("Invalid combined timing")
        index[key] = row
    if set(index) != {(w,s,side,i) for w,s in GROUPS for side in SIDES for i in range(count)}:
        raise ValueError("Missing sessions")
    rng = random.Random(data["seed"])
    draws = [rng.choices(range(count),k=count) for _ in range(2000)]
    report = []
    for w,s in GROUPS:
        trials = [[index[w,s,side,i] for i in range(count)] for side in SIDES]
        row = dict(width=w,size=s)
        for metric in heaps:
            row[metric] = [statistics.median(r[metric] for r in group) for group in trials]
        for stage in stages:
            a,b = [[r["metrics"][stage] for r in group] for group in trials]
            old, new = summary(a), summary(b)
            deltas = []
            for draw in draws:
                x,y = (summary([group[i] for i in draw]) for group in (a,b))
                deltas.append(y[0]-x[0])
            deltas.sort()
            row[stage] = dict(median=[old[0],new[0]],p95=[old[1],new[1]],
                              change=new[0]-old[0],ci95=[deltas[49],deltas[1949]],
                              fasterSessions=sum(statistics.median(y)<statistics.median(x) for x,y in zip(a,b)))
        report.append(row)
    return report
