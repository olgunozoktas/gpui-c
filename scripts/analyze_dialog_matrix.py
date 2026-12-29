"""Paired session bootstrap for the local dialog comparison."""
import argparse
import json
import math
import random
import statistics
from pathlib import Path


def summary(rows):
    values = sorted(x for row in rows for x in row)
    return statistics.median(values), values[math.ceil(.95*len(values))-1]


def contrasts(cells):
    old, renderer, host, both, base, candidate = cells
    return {
        "renderer": ((renderer-old)+(both-host))/2,
        "host": ((host-old)+(both-renderer))/2,
        "interaction": both-host-renderer+old,
        "overlay": candidate-base,
    }


def analyze(data):
    count = data["sessions"]
    if count < 6:
        raise ValueError("Use the full matrix, not a smoke run")
    rng = random.Random(data["seed"])
    names = ("h0r0","h0r1","h1r0","h1r1","base","candidate")
    draws = [rng.choices(range(count),k=count) for _ in range(2000)]
    output = []
    for width in (1360,390):
        trials = [t for t in data["trials"] if t["width"] == width]
        lookup = {(r["site"],r["session"]):r for r in trials}
        if len(lookup) != count*len(names) or len(lookup) != len(trials):
            raise ValueError("Unbalanced matrix")
        for mode in ("plain","traced"):
            groups = [[lookup[name,i]["times"][mode] for i in range(count)] for name in names]
            if any(len(batch) != data["samples"] for group in groups for batch in group):
                raise ValueError("Missing samples")
            observed = [summary(group) for group in groups]
            effects = {}
            for index, key in enumerate(("median","p95")):
                estimates = contrasts([s[index] for s in observed])
                samples = {k:[] for k in estimates}
                for draw in draws:
                    values = [summary([g[i] for i in draw])[index] for g in groups]
                    for k,value in contrasts(values).items():
                        samples[k].append(value)
                effects[key] = {}
                for k,value in estimates.items():
                    dist = sorted(samples[k])
                    effects[key][k] = dict(delta=value,low=dist[49],high=dist[1949])
            metrics = {name:dict(median=m,p95=p) for name,(m,p) in zip(names,observed,strict=True)}
            output.append(dict(width=width,mode=mode,metrics=metrics,effects=effects))
    return output


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("raw",type=Path)
    args = parser.parse_args()
    data = json.loads(args.raw.read_text())
    data["summary"] = analyze(data)
    print(json.dumps(data,separators=(",",":")))
