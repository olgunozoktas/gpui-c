"""Compare portable account builds. Pass baseline, candidate, output JSON."""
import hashlib
import json
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile


def sample(binary, view, image):
    p = subprocess.run([binary, view, image], capture_output=True, text=True, check=True)
    data = json.loads(p.stdout)
    if data["view"] != view or len(data["redraw_ns"]) != 101 or min(data["redraw_ns"]) <= 0:
        raise ValueError(view)
    heights = dict(pair.split("=") for pair in p.stderr.split())
    return {"sha256": hashlib.sha256(image.read_bytes()).hexdigest(),
            "logical_height": {k: float(v) for k, v in heights.items()},
            "redraw_ns": data["redraw_ns"]}


def measure(old, new, image):
    for view in ("desktop", "compact"):
        if sample(old, view, image)["sha256"] != sample(new, view, image)["sha256"]:
            raise ValueError(f"{view} pixels changed")
    results = {}
    for view in ("short", "landscape", "low", "short2x"):
        runs = {"baseline": [], "candidate": []}
        builds = [("baseline", old), ("candidate", new)]
        for i in range(6):
            for name, binary in builds:
                runs[name].append(sample(binary, view, image))
            builds.reverse()
        for name, samples in runs.items():
            if any(s["sha256"] != samples[0]["sha256"] or
                   s["logical_height"] != samples[0]["logical_height"] for s in samples):
                raise ValueError(f"unstable {view} {name}")
            if name == "candidate" and samples[0]["logical_height"] != {"email": 44, "submit": 44}:
                raise ValueError(f"incorrect geometry for {view}")
            times = sorted(t for s in samples for t in s["redraw_ns"])
            print(view, name, samples[0]["logical_height"], statistics.median(times),
                  times[(95 * len(times) - 1) // 100])
        results[view] = runs
    return results


if __name__ == "__main__":
    old, new, output = sys.argv[1:]
    with tempfile.TemporaryDirectory() as tmp:
        report = measure(old, new, Path(tmp) / "frame.ppm")
    Path(output).write_text(json.dumps(report, separators=(",", ":")) + "\n")
