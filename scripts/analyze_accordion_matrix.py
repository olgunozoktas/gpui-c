"""Paired whole-session analysis for ordinary Accordion activations."""
import argparse
import json
import random
from pathlib import Path

from analyze_dialog_matrix import summary
from bench_accordion_matrix import SITES


def contrasts(values):
    if len(values)==2:
        return dict(release=values[1]-values[0])
    old, wasm, adapter, both, base, candidate = values
    return dict(jsOldWasm=adapter-old, jsNewWasm=both-wasm,
                wasmOldJs=wasm-old, wasmNewJs=both-adapter,
                historical=both-old, release=candidate-base)


def analyze(data,sites=SITES):
    count = data["sessions"]
    if count < 6:
        raise ValueError("Use full sessions")
    rng = random.Random(data["seed"])
    draws = [rng.choices(range(count),k=count) for _ in range(2000)]
    index = {}
    for trial in data["trials"]:
        if trial["trace"]:
            continue
        for row in trial["rows"]:
            key = trial["width"],row["pointer"],trial["site"],trial["session"]
            if key in index or any(len(row[k]) != data["samples"] for k in ("times","dispatch")):
                raise ValueError("Invalid paired trial")
            index[key] = row
    if len(index) != count*len(sites)*4:
        raise ValueError("Incomplete matrix")
    output = []
    for width in (390,1360):
        for pointer in ("heading","parked"):
            for stage in ("dispatch","times"):
                groups = [[index[width,pointer,s,i][stage] for i in range(count)] for s in sites]
                observed = [summary(g) for g in groups]
                metrics = {s:dict(median=m,p95=p) for s,(m,p) in zip(sites,observed,strict=True)}
                samples = []
                for draw in draws:
                    values = [summary([g[i] for i in draw]) for g in groups]
                    samples.append([contrasts(v) for v in zip(*values)])
                effects = {}
                for i,stat in enumerate(("median","p95")):
                    effects[stat] = {}
                    for key,value in contrasts([pair[i] for pair in observed]).items():
                        dist = sorted(row[i][key] for row in samples)
                        effects[stat][key] = dict(delta=value,low=dist[49],high=dist[1949])
                output.append(dict(width=width,pointer=pointer,stage=stage,metrics=metrics,effects=effects))
    return output


def paint_gate(report):
    rows = []
    for run in report["runs"]:
        counts = run["counts"]
        parked = [w for t in run["trials"] for w in t["parked"]]
        if (len(counts)!=4 or len(parked)!=96 or any(w[4] or w[5]!=w[6] for w in parked)
                or any(c["idlePaints"] or c["followUpPaints"] or c["burstPaints"]!=2
                       or c["forcedPaints"]!=16 or c["idle"]!=40 for c in counts)):
            raise ValueError("Unexpected #68 paint counts")
        rows.append(dict(width=run["width"],site=run["site"],counts=counts,
                         parkedExtra=[w[4] for w in parked]))
    if len(rows)!=4 or {(r["site"],r["width"]) for r in rows} != {
            (s,w) for s in ("base","candidate") for w in (390,1360)}:
        raise ValueError("Incomplete #68 controls")
    return rows


if __name__=="__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("raw",type=Path)
    parser.add_argument("paint",type=Path)
    parser.add_argument("--pair",action="store_true")
    args = parser.parse_args()
    data = json.loads(args.raw.read_text())
    data["paintGate"] = paint_gate(json.loads(args.paint.read_text()))
    data["summary"] = analyze(data,SITES[-2:] if args.pair else SITES)
    print(json.dumps(data,separators=(",",":")))
