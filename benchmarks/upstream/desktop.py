"""Linux desktop comparison. Run inside a dedicated Xvfb instance."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
from statistics import median
import subprocess
import tomllib

HERE = Path(__file__).resolve().parent
C = HERE.parents[1] / "build/release-native"
RUST = HERE / "target/release"
TEXT = ("text_repeat", "text_change", "text_scroll")
MEMORY = ("rows_50000", "rows_500000")
FRAMES = 40
WARMUP = 8


def require(ok, message):
    if not ok:
        raise ValueError(message)


def run(*command, **flags):
    env = os.environ.copy()
    for key in ("DUMP_FRAMES", "CHECK_GLYPHS", "PROFILE_PASS"):
        env.pop(key, None)
    return subprocess.check_output(command, env=env | flags, timeout=60)


def text_trace(binary, check=False):
    out = run(binary, **({"CHECK_GLYPHS": "1"} if check else {}))
    samples = {name: [] for name in TEXT}
    trace = []
    for line in out.decode().splitlines():
        name, frame, count, ns, width, ids = line.split()
        require(int(frame) == len(samples[name]) and int(ns) > 0, line)
        require(int(count) == 3392 and 0 < float(width) < math.inf, line)
        samples[name].append(int(ns))
        trace.append((name, int(frame), float(width), ids))
    require(all(len(s) == FRAMES for s in samples.values()), "missing text samples")
    return samples, trace


def raster(*cmd):
    samples, hashes = [], []
    for line in run(*cmd).decode().splitlines():
        name, frame, checksum, ns = line.split()
        require(name == "raster" and int(frame) == len(samples) and int(ns) > 0, line)
        hashes.append(checksum)
        samples.append(int(ns))
    require(len(samples) == FRAMES and len(set(hashes)) == FRAMES, "invalid raster trace")
    return samples, hashes


def render_pass(*cmd):
    samples = []
    for line in run(*cmd, PROFILE_PASS="1").decode().splitlines():
        name, frame, ns = line.split()
        require(name == "pass" and int(frame) == len(samples) and int(ns) > 0, line)
        samples.append(int(ns))
    require(len(samples) == FRAMES, "missing timestamp queries")
    return samples


def verify():
    rgba = run(C / "raster", DUMP_FRAMES="1")
    require(len(rgba) == FRAMES * 640 * 480 * 4, "missing RGBA output")
    for cmd in ((C / "raster", "vk"), (RUST / "raster",)):
        pixels = run(*cmd, DUMP_FRAMES="1")
        if rgba != pixels:
            mismatches = sum(a != b for a, b in zip(rgba, pixels))
            raise ValueError(f"{cmd}: {mismatches} different channels, {len(pixels)} bytes")
    widths = {}
    reference = None
    for key, binary in (("c", C), ("rust", RUST)):
        _, trace = text_trace(binary / "text", True)
        ids = [(n, i, digest) for n, i, _, digest in trace]
        require(len(set(d for n, _, d in ids if n == "text_change")) == FRAMES, "stale glyphs")
        if reference is not None:
            require(ids == reference, "glyph ID trace mismatch")
        reference = ids
        widths[key] = sorted(set(w for _, _, w, _ in trace))
    return dict(rgba_sha256=hashlib.sha256(rgba).hexdigest(), rgba_bytes=len(rgba),
                glyphs_per_batch=3392, glyph_checksums=reference, widths_px=widths)


def summary(pairs):
    result = {}
    for name in (*TEXT, *MEMORY, "map", "paint", "pass", "vulkan", "simd"):
        other = "raster" if name in ("vulkan", "simd") else name
        start = 0 if name in MEMORY or name in ("map", "paint") else WARMUP
        c = [median(p["c"][name][start:]) for p in pairs]
        rust = [median(p["rust"][other][start:]) for p in pairs]
        divisor = 1 if name in MEMORY else 1000
        result[name] = dict(c=median(c)/divisor, rust=median(rust)/divisor,
                            unit="KiB" if divisor == 1 else "µs",
                            ratio=median(rust)/median(c), wins=sum(x < y for x, y in zip(c, rust)))
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rounds", type=int, default=8)
    parser.add_argument("--out", type=Path, default=C / "desktop.json")
    args = parser.parse_args()
    require(args.rounds >= 2 and args.rounds % 2 == 0, "use an even round count")
    require(os.environ.get("DISPLAY"), "run under xvfb-run")
    version = run("vulkaninfo", "--summary").decode()
    info = [s.strip() for s in version.splitlines() if s.strip().startswith(
        ("deviceType", "deviceName", "driverInfo", "apiVersion"))]
    require(len([s for s in info if s.startswith("deviceName")]) == 1, "select one Vulkan ICD")
    packages = tomllib.loads((HERE / "Cargo.lock").read_text())["package"]
    report = dict(adapters=info, lp_num_threads=os.getenv("LP_NUM_THREADS"), cpus=sorted(os.sched_getaffinity(0)),
                  model=next(s.split(":")[1].strip() for s in Path("/proc/cpuinfo").read_text().splitlines()
                             if s.startswith("model name")),
                  rustc=run("rustc", "--version").decode().strip(),
                  gcc=run("gcc", "-dumpfullversion").decode().strip(),
                  crates={p["name"]: p["version"] for p in packages if p["name"] in
                          ("gpui", "gpui_platform", "gpui_renderer_wgpu", "wgpu")},
                  font_sha256=hashlib.sha256(Path("/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf").read_bytes()).hexdigest(),
                  validation=verify(), warmup=WARMUP, rounds=[])
    print("Pixel and glyph traces match", report["validation"]["widths_px"], flush=True)
    for r in range(args.rounds):
        pair = {}
        checks = {}
        for key in (("c", "rust") if r % 2 == 0 else ("rust", "c")):
            binary = C if key == "c" else RUST
            samples, trace = text_trace(binary / "text")
            require(sorted(set(w for _, _, w, _ in trace)) == report["validation"]["widths_px"][key],
                    "text width changed")
            for name in MEMORY:
                rows = int(name.split("_")[1])
                raw = json.loads(run(binary / "memory", str(rows)))
                require(raw["rows"] == rows and raw["delta_kib"] == raw["after_kib"] - raw["before_kib"] > 0,
                        "memory sample failed")
                require(checks.setdefault(name, raw["checksum"]) == raw["checksum"], name)
                samples[name] = [raw["delta_kib"]]
                samples[name + "_rss"] = raw
            windows = [tuple(map(int, run(C / "observe", binary / "window").split())) for _ in range(3)]
            require(all(0 < a <= b for a, b in windows), "bad X11 time")
            samples["map"], samples["paint"] = zip(*windows)
            for backend in (("vulkan", "simd") if key == "c" else ("raster",)):
                samples[backend], hashes = raster(binary / "raster", *(["vk"] if backend == "vulkan" else []))
                require(checks.setdefault("rgba", hashes) == hashes, "timed raster changed")
            samples["pass"] = render_pass(binary / "raster", *(["vk"] if key == "c" else []))
            pair[key] = samples
        report["rounds"].append(pair)
        print(f"Completed {r+1}/{args.rounds}", flush=True)
    report["summary"] = summary(report["rounds"])
    args.out.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report["summary"], indent=2))


if __name__ == "__main__":
    main()
