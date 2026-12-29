"""Run paired, CPU-pinned traces against the published gpui crate on Linux."""
import argparse
import json
import os
from pathlib import Path
from statistics import median
import struct
import subprocess
import tomllib

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
BUILD = ROOT / "build/release-native"
NAMES = ("open", "wheel", "jump", "restore", "hover", "scene")
FRAMES, WARMUP = 40, 8


def expected(name, frame):
    # Independently reconstruct anchors from the input heights and pixel offsets.
    result = 0
    for i in range(1 if name == "open" else 512):
        if name == "open":
            target = frame * 193 + 1
        elif name == "restore":
            target = ((i * 1877 + frame * 73) % 49960) * 24 + (i + frame) % 24
            bits, = struct.unpack("<I", struct.pack("<f", target))
            result = (result * 257 + bits) % (1 << 64)
            continue
        elif name == "jump":
            target = 1 + (i * 73939 + frame * 977) % 1199000
        else:
            target = 1 + min(i, 512 - i) * 37 + frame % 24
        row, offset = divmod(target, 24)
        bits, = struct.unpack("<I", struct.pack("<f", offset))
        result = (result * 257 + (row << 32) + bits) % (1 << 64)
    return result


def parse(text):
    times = {name: [] for name in NAMES}
    checks = {name: [] for name in NAMES}
    for line in text.splitlines():
        name, frame, checksum, ns = line.split()
        i = int(frame)
        if i != len(checks[name]) or int(ns) <= 0:
            raise ValueError(line)
        if name in ("open", "wheel", "jump", "restore") and int(checksum) != expected(name, i):
            raise ValueError(f"Incorrect row anchor trace: {line}")
        checks[name].append(checksum)
        times[name].append(int(ns))
    if any(len(v) != FRAMES or len(set(v)) < 2 for v in checks.values()):
        raise ValueError("Incomplete or constant trace")
    return times, checks


def summarize(rounds, name):
    data = {key: [median(pair[key][name][WARMUP:]) for pair in rounds]
            for key in ("c", "rust")}
    c, rust = (median(data[key]) for key in ("c", "rust"))
    return dict(c_us=c / 1000, rust_us=rust / 1000, ratio=rust / c,
                wins=sum(x < y for x, y in zip(data["c"], data["rust"])))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cpu", type=int, default=min(os.sched_getaffinity(0)))
    parser.add_argument("--rounds", type=int, default=8)
    parser.add_argument("--out", type=Path, default=BUILD / "upstream.json")
    args = parser.parse_args()
    if args.rounds < 2 or args.rounds % 2:
        parser.error("Choose an even number of rounds >= 2")
    if args.cpu not in os.sched_getaffinity(0):
        parser.error("CPU outside the allowed set")
    subprocess.run(["cmake", "--preset", "release-native"], cwd=ROOT, check=True)
    subprocess.run(["cmake", "--build", BUILD, "--target", "gpui_c_static", "-j4"], check=True)
    subprocess.run(["gcc", "-std=c23", "-march=native", "-O3", "-DNDEBUG",
                    "-I", ROOT / "include", HERE / "direct.c", BUILD / "libgpui_c.a",
                    "-lm", "-lpthread", "-ldl", "-o", BUILD / "direct"], check=True)
    env = dict(os.environ, RUSTFLAGS="-C target-cpu=native", CARGO_TARGET_DIR=str(HERE / "target"))
    subprocess.run(["cargo", "build", "--locked", "--release"], cwd=HERE, env=env, check=True)
    package = next(p for p in tomllib.loads((HERE / "Cargo.lock").read_text())["package"]
                   if p["name"] == "gpui")
    binaries = {"c": BUILD / "direct", "rust": HERE / "target/release/gpui-direct"}
    report = dict(gpui=package["version"], crate_sha256=package["checksum"],
                  cpu=next(line.split(":")[1].strip() for line in Path("/proc/cpuinfo").read_text().splitlines()
                           if line.startswith("model name")), logical_cpu=args.cpu,
                  gcc=subprocess.check_output(["gcc", "-dumpfullversion"], text=True).strip(),
                  rustc=subprocess.check_output(["rustc", "--version"], text=True).strip(),
                  warmup=WARMUP, frames=FRAMES, rounds_ns=[])
    for r in range(args.rounds):
        pair = {}
        for key in (("c", "rust") if r % 2 == 0 else ("rust", "c")):
            output = subprocess.check_output(["taskset", "-c", str(args.cpu), binaries[key]], text=True)
            pair[key], checks = parse(output)
            reference = report.setdefault("checksums", checks)
            for name in NAMES:
                for i, (actual, want) in enumerate(zip(checks[name], reference[name])):
                    if actual != want:
                        raise ValueError(f"{key} {name} frame {i}: {actual} != {want}")
        report["rounds_ns"].append(pair)
    report["summary"] = {name: summarize(report["rounds_ns"], name) for name in NAMES}
    print(json.dumps(report["summary"], indent=2))
    args.out.write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()
