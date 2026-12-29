"""Measure the actual control contract in a fresh, private 24-bit X server."""
import argparse
import hashlib
import json
import platform
import re
import statistics
import subprocess
from pathlib import Path


def validate(binary):
    cache = (binary.parent / "CMakeCache.txt").read_text()
    for key in ["CMAKE_BUILD_TYPE:STRING=Release", "GPUI_ENABLE_GSAP:BOOL=ON", "GPUI_ENABLE_X11:BOOL=ON"]:
        if key not in cache.splitlines():
            raise RuntimeError(f"Expected {key}")


def sample(binary):
    log = subprocess.check_output(["xvfb-run", "-a", "-s", "-screen 0 1024x768x24", str(binary)],
                                  timeout=30, text=True)
    samples = [[int(a), int(b)] for a, b in re.findall(r"^agent_x11_ns (\d+) (\d+)$", log, re.M)]
    if len(samples) != 100 or any(not 0 < a <= b for a, b in samples):
        raise RuntimeError("Missing or invalid X11 measurements")
    return samples


def report(binary, runs):
    fields = ["submitted", "observed"]
    result = {}
    for i, name in enumerate(fields):
        times = sorted(pair[i] for run in runs for pair in run)
        result[name] = dict(medianUs=statistics.median(times) / 1000, p95Us=times[(len(times) * 95 + 99) // 100 - 1] / 1000)
    return dict(system=platform.system(), machine=platform.machine(), preset="release-gsap",
                binarySha256=hashlib.sha256(binary.read_bytes()).hexdigest(),
                fixture="Xvfb 1024x768x24, mapped 180x240 software window, alternating checkbox, 8 warmups per run",
                scope="From action mask query to frame submission and to matching server RGB via XGetImage. "
                      "Includes state checks and polling. No physical display or input latency.",
                statistics="Pooled median and nearest-rank p95", summary=result, columnsNs=fields, runs=runs)


def measure(baseline=None):
    current = Path(__file__).resolve().parents[1] / "build/release-gsap/test_agent_x11"
    validate(current)
    if baseline is None:
        return report(current, [sample(current) for _ in range(3)])
    validate(baseline)
    runs = {"baseline": [], "current": []}
    binaries = {"baseline": baseline, "current": current}
    for i in range(8):
        for key in (reversed(binaries) if i % 2 else binaries):
            runs[key].append(sample(binaries[key]))
    return dict(order="Alternating baseline-first and current-first, eight pairs",
                **{key: report(binary, runs[key]) for key, binary in binaries.items()})


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--baseline", type=Path, help="Trusted prior release-gsap test_agent_x11 executable")
    print(json.dumps(measure(parser.parse_args().baseline), separators=(",", ":")))
