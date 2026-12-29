"""Combine balanced pointer_trace.mjs trials for the public report."""
import json
import statistics
import sys
from pathlib import Path


def combine(paths):
    trials = [json.loads(Path(path).read_text()) for path in paths]
    if len(trials) < 2 or len(trials) % 2:
        raise ValueError("Provide alternating forward and reverse trials")
    first = trials[0]
    for i, trial in enumerate(trials):
        if trial["reverse"] != bool(i % 2):
            raise ValueError("Unbalanced start order")
        for key in ("names","cpu","node","modules","rounds","warmups","traces","viewport","scene"):
            if trial[key] != first[key]:
                raise ValueError(f"Unmatched {key}")
    summary = []
    for group in zip(*(trial["runs"] for trial in trials),strict=True):
        run = group[0]
        for other in group:
            if any(other[key] != run[key] for key in ("trace","theme","digest")):
                raise ValueError("Trace or output changed across trials")
        times, counts = [], []
        for rows in zip(*(entry["rows"] for entry in group),strict=True):
            if len({row["rendered"] for row in rows}) != 1:
                raise ValueError("Render counts changed across trials")
            counts.append(rows[0]["rendered"])
            times.append(statistics.median(statistics.median(row["ms"]) for row in rows))
        changes = [statistics.median(entry["paired_change_pct"][i] for entry in group)
                   for i in range(2)]
        summary.append(dict(trace=run["trace"],theme=run["theme"],rendered=counts,
                            median_ms=times,paired_change_pct=changes))
    return dict(summary=summary, trials=trials)


if __name__ == "__main__":
    print(json.dumps(combine(sys.argv[1:]),allow_nan=False,separators=(",",":")))
