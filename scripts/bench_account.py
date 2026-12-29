"""Linux process samples and empty native account reference renders."""
import json
import os
from pathlib import Path
import statistics
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
exe = root / "build/release-gsap/bench_account"
report = {}
with tempfile.TemporaryDirectory() as tmp:
    for name in ("compact", "desktop"):
        runs = []
        image = Path(tmp) / (name + ".ppm")
        for i in range(5):
            with tempfile.TemporaryFile() as out:
                with subprocess.Popen([exe, name, image], stdout=out) as process:
                    _, status, usage = os.wait4(process.pid, 0)
                    process.returncode = os.waitstatus_to_exitcode(status)
                    if process.returncode:
                        raise RuntimeError(f"{name} failed with status {status}")
                out.seek(0)
                data = json.load(out)
            data["peak_rss_kib"] = usage.ru_maxrss
            runs.append(data)
            if i == 0:
                reference = image.read_bytes()
            elif image.read_bytes() != reference:
                raise RuntimeError("Inconsistent rendering")
        report[name] = runs
        samples = sorted(ns for run in runs for ns in run["redraw_ns"])
        print(name, "median startup ns", statistics.median(r["startup_ns"] for r in runs),
              "median peak KiB", statistics.median(r["peak_rss_kib"] for r in runs),
              "p50/p95 ns", samples[252], samples[479])
        subprocess.run(["convert", image, "-strip", root / f"docs/account-{name}.png"], check=True)
(root / "reports/benchmarks/native-account.json").write_text(json.dumps(report, indent=2) + "\n")
