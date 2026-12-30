"""Time account keyboard focus changes on a private 24-bit X server."""
import hashlib
import json
import os
import platform
import re
import statistics
import subprocess
from pathlib import Path

from bench_agent_x11 import validate


def sample(binary):
    env = dict(os.environ, GPUI_TEST_XVFB="1", GPUI_BENCH_ACCOUNT="1")
    env.pop("GPUI_ACCOUNT_CAPTURE_DIR", None)
    log = subprocess.check_output(
        ["xvfb-run", "-a", "-s", "-screen 0 1024x768x24", str(binary)],
        env=env,
        timeout=30, text=True,
    )
    samples = {"dark": [], "light": []}
    for line in log.splitlines():
        if not line.startswith("account_x11_ns"):
            continue
        match = re.fullmatch(r"account_x11_ns (dark|light) ([1-9][0-9]*)", line)
        if not match:
            raise RuntimeError("Invalid account X11 measurement")
        samples[match[1]].append(int(match[2]))
    if any(len(times) != 32 for times in samples.values()):
        raise RuntimeError("Expected 32 account X11 measurements per theme")
    return samples


def measure():
    binary = Path(__file__).resolve().parents[1] / "build/release-gsap/test_account_x11"
    validate(binary)
    runs = [sample(binary) for _ in range(3)]
    summary = {}
    for theme in runs[0]:
        times = sorted(ns for run in runs for ns in run[theme])
        summary[theme] = dict(medianUs=statistics.median(times) / 1000,
                              p95Us=times[(len(times) * 95 + 99) // 100 - 1] / 1000)
    return dict(system=platform.system(), machine=platform.machine(), preset="release-gsap",
                binarySha256=hashlib.sha256(binary.read_bytes()).hexdigest(),
                fixture="Xvfb 1024x768x24, mapped 390x640 software window at scale 1, alternating "
                        "password and email focus, 4 warmups then 32 samples per theme per run",
                scope="Synthetic Tab key send through full XGetImage RGB comparison, including "
                      "synchronization, frame rendering and polling. Excludes hardware input and scanout.",
                statistics="Pooled median and nearest-rank p95 per theme", summary=summary, runsNs=runs)


if __name__ == "__main__":
    print(json.dumps(measure(), separators=(",", ":")))
