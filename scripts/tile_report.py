"""Validate and display the paired dashboard renderer trials."""
import json
from pathlib import Path
from statistics import median

from dashboard_report import KEYS, METRICS, block_summary, paired

TRIALS = (
    ("control", "Same binary", "base", "base"),
    ("flat", "Distance", "base", "flat"),
    ("fill", "Inline 1", "base", "fill"),
    ("repeat", "Inline 2", "base", "fill"),
    ("wide", "Packed 1", "base", "wide"),
    ("again", "Packed 2", "base", "wide"),
    ("merged", "Release 1", "harden", "merged"),
    ("recheck", "Release 2", "harden", "merged"),
)


def tile_report(root):
    base = Path(root) / "reports/benchmarks"
    data = json.loads((base / "tile-rows.json").read_text())
    original = json.loads((base / "dashboard-idle.json").read_text())["startup"]
    modules = data["modules"]
    startup = data["startup"]
    if (startup["snapshot"] != original["snapshot"] or len(startup["snapshot"]) != 48
            or data["profile"]["sha256"] != modules["base"]["scalar"]["sha256"]
            or data["profile"]["redraw"]["check"] != data["probe"]["hash"]
            or any(modules[a]["native"] != modules[b]["native"]
                   for a, b in (("base", "wide"), ("harden", "merged")))):
        raise ValueError("Unexpected tile baseline or profile")
    rows, bars, sizes = [], [], []
    for target in ("scalar", "simd128"):
        if modules["base"][target]["sha256"] != original["modules"][target]["compact"]["sha256"]:
            raise ValueError("Unrecognized baseline")
        for name, key in zip(("base", "wide"), KEYS):
            if modules[name][target]["sha256"] != startup["modules"][target][key]["sha256"]:
                raise ValueError("Startup pair changed")
        for metric in METRICS:
            paired(startup, target, metric)
        sizes.append(modules["merged"][target]["bytes"] - modules["harden"][target]["bytes"])
        for trial, label, a, b in TRIALS:
            sample = data[f"{trial}-{target}"]
            hashes = [modules[name][target]["sha256"] for name in (a, b)]
            if (a == b) != (hashes[0] == hashes[1]):
                raise ValueError("Unexpected duplicate module")
            result = block_summary(sample, target, hashes, startup["browser"])
            before, after, delta = result["active"]
            change = 100 * delta / before
            p95 = sorted(r["b"]["active"] for v in sample["visits"] for r in v["rows"])[45]
            rows.append(f"<tr><th>{target}</th><td>{label}</td><td>{before/1000:.1f}</td>"
                        f"<td>{after/1000:.1f}</td><td>{change:+.1f}%</td><td>{p95/1000:.1f}</td>"
                        f'<td>{result["idle"][2]:+.1f}</td><td>{result["lifecycle"][2]/1000:+.1f}</td></tr>')
            if a == "harden":
                bars.append((target, label[-1], change))
    scale = max(abs(change) for _, _, change in bars) or 1
    plot = "".join(f'<div class="plot-row"><span>{target} · {run}</span>'
                   f'<svg aria-hidden="true" width="100%" height="10">'
                   f'<rect width="{100*abs(change)/scale:.2f}%" height="10" rx="3"/></svg>'
                   f'<span>{change:+.1f}%</span></div>' for target, run, change in bars)
    eligible = data["probe"]["rows"]
    return f'''<h2 id="tile-rows">Active dashboard redraws</h2>
<figure class="wasm-plot mount-plot"><figcaption><strong>Change in time per frame</strong>
<span>Two release trials · Negative means faster · Chromium with GSAP</span></figcaption>
<div class="plot-group">{plot}</div></figure>
<p>Full rows of 64 pixels use 32 paired stores in scalar WebAssembly or 16 vector
stores in SIMD128. Clears replace every pixel. Translucent objects still blend
with the background. Module sizes increased by {sizes[0]} and {sizes[1]} bytes respectively.</p>
<details><summary>Compare the three approaches and control runs</summary>
<p>The distance shortcut applied to {eligible[1]:,} of {eligible[0]:,} rounded tile rows
but gave no clear speedup. Inlining 64 single-pixel writes slowed both variants.
Packed writes use one shared function. The first six trials compare with 71f3bd9.
Release trials include the same extreme-radius fixes on both sides, comparing
3ac3c6f with cef778f.</p>
<p>Each visit alternates eight blocks after four warmups. Each block redraws 96 frames.
Before and after show the median of six visit medians. Change is the median of
within-visit paired differences divided by the before value. P95 covers 48 after-block
averages. Idle and lifecycle are paired time differences.</p>
<div class="scroll-table" tabindex="0" role="region" aria-label="Tile experiments">
<table class="data-tbl"><thead><tr><th>Variant</th><th>Trial</th><th>Before µs</th>
<th>After µs</th><th>Change</th><th>P95 µs</th><th>Idle ns</th><th>Lifecycle µs</th>
</tr></thead><tbody>{''.join(rows)}</tbody></table></div></details>
<p><a href="tile-rows.json" download>Download raw samples, module hashes and rejected patches</a></p>'''
