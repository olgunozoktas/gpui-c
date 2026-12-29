"""Publish equal-workload remount capacity and independent paired timings."""
import json
from math import ceil, isfinite
from pathlib import Path
from statistics import median

CAP = 256 * 1024 * 1024
FILES = ("mount-before", "mount-after", "mount-timing", "mount-repeat")


def wasm_mount_report(root):
    before, after, first, repeat = [
        json.loads((Path(root) / "reports/benchmarks" / f"{name}.json").read_text())
        for name in FILES
    ]
    if after["regressions"] or len(first["snapshot"]) != 48 or first["snapshot"] != repeat["snapshot"]:
        raise ValueError("Unexpected remount or rendering result")
    out = ['''<h2 id="remount">Capacity after reopening dashboards · allocator trial</h2>
<p>We opened as many 760 × 320 dashboards as would fit in one 256 MiB WebAssembly
module. We then closed and reopened them ten times. Both scalar and SIMD128
kept their original capacity with the new allocator.</p>
<figure class="wasm-plot mount-plot"><figcaption><strong>Live dashboards after ten cycles</strong>
<span>Chromium · One additional failed creation per cycle</span></figcaption>
<div class="plot-group">''']
    rows = []
    for profile, label in (("plain", "Plain"), ("gsap", "GSAP")):
        for mode, description in (("failed_create", "At limit"), ("normal", "Full teardown"),
                                  ("partial", "Alternating slots")):
            cells = []
            for data, version in ((before, "Before"), (after, "After")):
                a, b = (data[profile][target] for target in ("scalar", "simd128"))
                if (data["cycles"] != 10 or data["max_bytes"] != CAP or
                        a[mode] != b[mode] or a["frames"] != 48 or b["frames"] != 48):
                    raise ValueError("Inconsistent capacity probes")
                rounds = a[mode]["rounds"]
                counts = [r["count"] for r in rounds]
                peaks = [r["retained_bytes"] for r in rounds]
                if len(rounds) != 11 or max(peaks) > CAP or not 0 < min(counts) <= max(counts) <= 8:
                    raise ValueError("Invalid mount counts or peak")
                if data is after and (min(counts) < a["capacity"] or len(set(peaks)) != 1):
                    raise ValueError("Unstable remounts")
                if mode == "failed_create":
                    out.append(f'<div class="plot-row"><span>{label} · {version}</span>'
                               f'<svg aria-hidden="true" width="100%" height="10">'
                               f'<rect width="{counts[-1]*12.5}%" height="10" rx="3"/></svg>'
                               f'<span>{counts[-1]} of 8</span></div>')
                cells.append(f'<td>{counts[0]} → {counts[-1]}</td><td>{peaks[-1]/1048576:.2f}</td>')
            rows.append(f'<tr><th scope="row">{label} · {description}</th>{"".join(cells)}</tr>')
    out.append('''</div></figure>
<p>First-fit reuse could spend a large block on a small request. The allocator now
splits free space, merges adjacent regions and reuses the released end of the heap.
The module retains pages after teardown. Its addressable size does not measure
live allocations or physical RAM.</p>
<details><summary>Capacity, retained memory and timing costs</summary>
<p>Each row shows the initial and final dashboard counts and final retained MiB.
At the limit, an extra failed creation can still grow memory. The slot ceiling is eight.</p>
<div class="scroll-table" role="region" tabindex="0" aria-label="Repeated mount capacity">
<table class="data-tbl"><thead><tr><th>Scenario</th><th>Before</th><th>MiB</th>
<th>After</th><th>MiB</th></tr></thead><tbody>''')
    out.extend(rows)
    out.append('''</tbody></table></div>
<p>GSAP timings in µs, median of visit medians and pooled p95. The first run used
six alternating pairs. A repeat used ten pairs on two logical CPUs. Each visit
used four warmups and twelve samples. Active samples average eight frames without
display presentation. Lifecycle includes creation, one dashboard step and teardown.</p>
<div class="scroll-table" role="region" tabindex="0" aria-label="Repeated timing comparison">
<table class="data-tbl"><thead><tr><th>Run</th><th>Metric</th><th>Before</th><th>After</th></tr></thead><tbody>''')
    for trial, name, count in ((first, "Initial", 6), (repeat, "Repeat", 10)):
        if len(trial["visits"]) != count:
            raise ValueError("Incomplete paired measurement")
        for target in ("scalar", "simd128"):
            for metric in ("create", "first_render", "active", "idle", "lifecycle"):
                cells = []
                for version, source in (("stock", before), ("compact", after)):
                    if trial["modules"][target][version]["sha256"] != source["gsap"][target]["sha256"]:
                        raise ValueError("Timing and capacity used different modules")
                    series = [visit["results"][target][version]["ns"][metric] for visit in trial["visits"]]
                    if any(len(row) != 12 or any(not isfinite(x) or x <= 0 for x in row) for row in series):
                        raise ValueError("Invalid timings")
                    samples = sorted(x for row in series for x in row)
                    p95 = samples[ceil(.95*len(samples))-1]
                    cells.append(f"<td>{median(map(median, series))/1000:.3f} / {p95/1000:.3f}</td>")
                out.append(f'<tr><th scope="row">{name} · {target}</th><td>{metric.replace("_", " ")}</td>{"".join(cells)}</tr>')
    out.append('</tbody></table></div></details><p>Raw JSON · ' +
               ' · '.join(f'<a href="{f}.json">{f[6:]}</a>' for f in FILES) + '</p>')
    return "".join(out)
