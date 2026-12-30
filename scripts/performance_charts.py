"""Selected comparisons for the performance tabs."""
import json
from pathlib import Path

from dashboard_report import block_summary


def _figure(title, sample, metric, rows, unit, note, source):
    longest = max(value for _, value in rows)
    bars = "".join(
        f'<div class="plot-row"><span>{label}</span>'
        f'<svg aria-hidden="true" width="100%" height="10">'
        f'<rect width="{100 * value / longest:.3f}%" height="10" rx="3"/></svg>'
        f'<span>{value:.2f} {unit}</span></div>'
        for label, value in rows
    )
    return f'''<figure class="wasm-plot">
<figcaption><strong>{title}</strong><span>{sample}</span></figcaption>
<div class="plot-key">Median time · Shorter bars are faster</div>
<div class="plot-group"><div class="plot-name">{metric}</div>{bars}</div>
<p>{note} <a href="{source}.json">Raw samples (JSON)</a></p>
</figure>'''


def charts(root):
    base = Path(root) / "reports/benchmarks"

    def read(name):
        return json.loads((base / f"{name}.json").read_text(encoding="utf-8"))

    dom = read("agent-dom")
    times = dom["median_us"]
    dashboard = read("dashboard-idle")
    startup = dashboard["startup"]
    trial = dashboard["gate-simd128"]
    builds = startup["modules"]["simd128"]
    hashes = [builds[key]["sha256"] for key in ("stock", "compact")]
    before, after, _ = block_summary(trial, "simd128", hashes, startup["browser"])["idle"]
    picker = read("combobox")
    edits = next(row["metrics"] for row in picker["summary"]
                 if row["width"] == 390 and row["size"] == 100000)

    return {
        "agents": _figure(
            "Syncing three unchanged checkboxes",
            f'Chromium · {len(dom["samples_us"]["keyed"])} rounds of {dom["iterations"]} updates',
            "Time per DOM update",
            [("Rebuild", times["rebuild"]), ("Reuse", times["keyed"])], "µs",
            "Reusing the same DOM nodes avoids rebuilding all three controls. "
            "Timing ends before paint and display.", "agent-dom"),
        "web": _figure(
            "Checking an idle dashboard",
            f'SIMD128 · {len(trial["visits"])} visits · {trial["idle_steps"]:,} calls per block',
            "Time per idle call",
            [("Before", before), ("After", after)], "ns",
            "The update skips 12 property reads when nothing changes. Bars show the "
            "median of visit medians. A simulated clock forces calls that a sleeping "
            "browser usually skips.", "dashboard-idle"),
        "kit": _figure(
            "Finding the last city in 100,000 options",
            f'Chromium · 390 px viewport · {picker["samples"]} samples per session',
            "Final edit through layout",
            [("Full list", edits["cold.layout"]["median"] / 1000),
             ("Prefix", edits["narrow.layout"]["median"] / 1000)], "ms",
            "Both searches find the same city. The prefix search starts with ten "
            "matches. Timing excludes entering the prefix and displaying the result.",
            "combobox"),
    }
