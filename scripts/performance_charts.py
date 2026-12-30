"""Selected comparisons for the performance tabs."""
import json
from pathlib import Path

from dashboard_report import block_summary


def _figure(title, sample, metric, rows, unit, note, source, *, series=None, digits=2, key='Median time · Shorter bars are faster'):
    scope = f"plot-{source}" if series is None else f"plot-{source}-{series}"
    longest = max(value for _, value in rows)
    bars = "".join(
        f'<div class="plot-row"><span>{label}</span>'
        f'<svg aria-hidden="true" width="100%" height="10">'
        f'<rect width="{100 * value / longest:.3f}%" height="10" rx="3"/></svg>'
        f'<span>{value:.{digits}f} {unit}</span></div>'
        for label, value in rows
    )
    return f'''<figure class="wasm-plot" data-gpui-scope="{scope}" data-gpui-component="benchmark">
<figcaption><strong>{title}</strong><span>{sample}</span></figcaption>
<div class="plot-key">{key}</div>
<div class="plot-group"><div class="plot-name">{metric}</div>{bars}</div>
<p>{note} <a href="{source}.json" data-gpui-id="{scope}-samples"
data-gpui-component="link" data-gpui-part="samples" data-gpui-action="navigate"
data-gpui-actions='["navigate"]' data-gpui-state='{{"disabled":false}}'>Raw samples (JSON)</a></p>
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


def seek_clock(report):
    """Count failed measurements without silently dropping zero-duration batches."""
    from statistics import median

    samples = report["samples"]
    passes = report["passes"]
    chosen = passes.index(report["selectedPasses"])
    if samples <= 0 or passes[0] != 1 or not chosen:
        raise ValueError("Missing seek timer comparison")
    pairs = []
    for variant in ("scalar", "simd128"):
        timings = report["variants"][variant]["timings"]
        for name, clock in (("Browser", "browser"), ("1 ms clock", "floor_ms")):
            traces = timings[clock]
            if len(traces) != len(passes) or any(len(row) != samples for row in traces):
                raise ValueError("Incomplete seek timing series")
            bars = []
            for caption, i in (("Before", 0), ("Now", chosen)):
                missed = sum(t <= 0 for t in traces[i])
                bars.append(f'<div class="plot-row"><span>{caption}</span>'
                            f'<svg aria-hidden="true" width="100%" height="10">'
                            f'<rect width="{100 * missed / samples:.3f}%" height="10" rx="3"/></svg>'
                            f'<span>{missed} / {samples}</span></div>')
            pairs.append(f'<div class="plot-group"><div class="plot-name">{variant.upper()} · {name}</div>'
                         + "".join(bars) + "</div>")
    costs = []
    for i, count in enumerate(passes[1:], 1):
        values = []
        for variant in ("scalar", "simd128"):
            raw = report["variants"][variant]["timings"]["browser"][i]
            if not all(t > 0 for t in raw):
                raise ValueError("Incomplete browser timing for batched seeks")
            values.append(f'<td>{median(raw) * count * report["seeksPerPass"] / 1000:.2f} ms</td>')
        costs.append(f'<tr><th scope="row">{count}</th>{"".join(values)}</tr>')
    return f"""
<h2 id="seek-clock">Why repeat the same list movements?</h2>
<figure class="wasm-plot">
<figcaption><span>Chromium {report["chromium"]} · Linux · 200,000 rows</span>
<strong>Runs that produced no measurable duration</strong></figcaption>
<p>A single pass of 4,000 seeks can finish before the browser clock advances.
The local test now repeats the same pass 64 times before reading the clock again.</p>
<div class="plot-key">Fewer missed runs is better · Full width represents {samples} attempts</div>
<div class="trace-grid seek-grid">{"".join(pairs)}</div>
<details><summary>Time spent per batch and clock settings</summary>
<p>The browser clock uses performance.now(). The second trial rounds that same clock down to whole milliseconds.
Each build ran eight warmups and 64 timed batches in rotating order. The table shows median time per complete batch on the browser clock.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Passes</th><th>Scalar</th><th>SIMD128</th></tr></thead>
<tbody>{"".join(costs)}</tbody></table></div>
<p>All three larger batches avoided missed runs here. We chose 64 passes for finer timing than 32 at about half the cost of 128.
The extra work improves the measurement. It does not speed up the list itself.</p></details>
<p><a href="seek-clock.json">Raw timings and build hashes</a> · <a href="#bench-live">Measure this browser</a></p>
</figure>"""


def dashboard_pairs(report):
    """Pool all timed pairs from the four local comparison sessions."""
    from statistics import median
    from math import isfinite

    sessions = report["sessions"]
    if len(sessions) != 4 or any([row["first"] for row in group] != ["scalar", "simd128"] * 2
                                 for group in sessions):
        raise ValueError("Missing or unbalanced dashboard pairs")
    rows = []
    for label in ("Scalar", "SIMD128"):
        times = [sample[label.lower() + "_ms"] for group in sessions for sample in group]
        if not all(isfinite(t) and t > 0 for t in times):
            raise ValueError("Invalid paired dashboard timing")
        rows.append((label, median(times)))
    ratio = rows[0][1] / rows[1][1]
    return '<h2 id="worker-pairs">Scalar and SIMD128 in one browser</h2>' + _figure(
        "40 dashboard frames", "Chromium 156 · Linux x86-64 · 16 pairs",
        f"Total time per trace · {ratio:.2f}× scalar / SIMD128", rows, "ms",
        'Four sessions measured four alternating pairs each after one warmup per build. '
        'All 120 animation values and the final 32-bit hash matched across runs. '
        'The timer includes setup of the dashboard and final hashing, excluding display time. '
        'These medians pool all 16 pairs from one machine. '
        '<a href="#bench-live">Compare builds on your device</a> ·', "dashboard-pairs")


def docs_scripts(report, theme):
    """Compare decoded JS bytes at the same initial state for each route."""
    routes = [
        ("performance/#worker-pairs", "Recorded results"),
        ("api/", "API guide"),
        ("performance/#bench-live", "Local lab"),
        ("components/button/", "Button demo"),
    ]
    groups = []
    for route, label in routes:
        bars = []
        for key, caption in (("before", "Before"), ("after", "After")):
            sizes = report[key][route].values()
            if not sizes or not all(type(size) is int and size > 0 for size in sizes):
                raise ValueError("Missing script measurement")
            total = sum(sizes)
            if total > 100000:
                raise ValueError("Adjust the shared script chart scale")
            bars.append(f'<div class="plot-row"><span>{caption}</span>'
                        f'<svg width="100%" height="10" aria-hidden="true">'
                        f'<rect width="{total / 1000:.3f}%" height="10" rx="3"/></svg>'
                        f'<span>{total:,} B</span></div>')
        groups.append(f'<div class="plot-group"><div class="plot-name">{label}</div>'
                      + "".join(bars) + "</div>")
    rows = []
    for route, label in routes:
        before, after = (sum(theme[k][route].values()) for k in ("before", "after"))
        rows.append(f"<tr><th scope='row'>{label}</th><td>{before:,}</td>"
                    f"<td>{after:,}</td><td>{after - before:+,}</td></tr>")
    return f"""<h2 id="docs-scripts">What loads before you run a benchmark?</h2>
<figure class="wasm-plot">
<figcaption><span>Chromium 156 · three cold visits per route and build</span>
<strong>JavaScript loaded on first visit</strong></figcaption>
<div class="plot-key">Decoded response bodies · 0 to 100,000 bytes · less is better</div>
<div class="trace-grid seek-grid">{"".join(groups)}</div>
<p>Recorded reports now wait until you choose <a href="#bench-live">Run locally</a>
to fetch the WASM loader and lab controls. Pages with a live canvas still need
the loader. Their controller grew by 781 bytes.</p>
<details><summary>What counts toward these totals?</summary>
<p>Each visit used a fresh browser context on a local HTTP server. Resource Timing
reported the same decoded script sizes on all three visits. The baseline was
589c55e. This counts JavaScript only, excluding HTML, CSS, WASM binaries, images
and network overhead. It measures neither compressed transfer size nor wait time.</p>
<a href="docs-scripts.json">Sizes by route and script</a></details>
<details><summary>How much did the theme and Showcase fixes add?</summary>
<p>Compared with 3d49266, the shared theme script grew from 184 to 1,593 bytes.
It handles theme changes even if the main module fails to load.
Removing duplicate handlers reduced the cost across both scripts.</p>
<div class="table-wrap"><table><caption>Decoded JavaScript bytes per visit</caption>
<thead><tr><th>Page</th><th>Before</th><th>After</th><th>Change</th></tr></thead>
<tbody>{"".join(rows)}</tbody></table></div>
<a href="theme-scripts.json">Inspect the three cold visits per build and route</a>
</details></figure>"""


def account_alerts(report):
    """Count clipped field groups by keyboard action, keeping text equivalents."""
    groups = []
    for action, title in [("submit", "Enter · submit"), ("tab", "Tab · password"),
                          ("back", "Shift + Tab · email")]:
        rows = []
        for key, label in (("before", "Before"), ("after", "After")):
            cases = report["visibility"][key]
            checks = [row["checks"][action] for row in cases if action in row["checks"]]
            if len(checks) != (32 if action == "submit" else 16):
                raise ValueError("Incomplete account alert data")
            missed = sum(row["above"] > 0 or row["below"] > 0 for row in checks)
            rows.append(f'<div class="plot-row"><span>{label}</span>'
                        f'<svg aria-hidden="true" width="100%" height="10">'
                        f'<rect width="{100 * missed / len(checks):.3f}%" height="10" rx="3"/></svg>'
                        f'<span>{missed} / {len(checks)}</span></div>')
        groups.append(f'<div class="plot-group"><div class="plot-name">{title}</div>'
                      + "".join(rows) + "</div>")
    edits = []
    for case in report["cases"]:
        mode = "Sign in" if case["mode"] == "login" else "Recovery"
        values = "".join(f'<td>{case[key]["medianUs"]:.1f} / {case[key]["p95Us"]:.1f}</td>'
                         for key in ("baseline", "candidate"))
        phase = "Idle" if case["status"] == "idle" else "Invalid"
        edits.append(f'<tr><th scope="row">{mode}</th><td>{phase}</td>{values}</tr>')
    return f"""<h2 id="account-alerts">Can you see the whole error?</h2>
<figure class="wasm-plot">
<figcaption><span>Chromium 156 · 64 keyboard checks</span>
<strong>Partly hidden labels, fields or errors</strong></figcaption>
<div class="plot-key">Fewer clipped groups is better · Full width means every check failed</div>
<div class="trace-grid">{"".join(groups)}</div>
<p>Submit an empty <a href="../ui/account.html">sign-in or recovery form</a>
with the email box near the bottom edge. The browser can leave the alert
below the screen even when the input has focus. The form now scrolls
the group into view. During correction, editing any field rechecks it
while at least one issue remains.</p>
<details><summary>Screen sizes and editing cost</summary>
<p>Compared with d7eaa84 at 320 × 240, 320 × 360, 390 × 360 and 1360 × 820 CSS pixels,
with 16 and 24 px root text, with and without a nested scroller. A one-pixel
tolerance allows for rounding. Only login has a password field.</p>
<div class="scroll-table"><table class="data-tbl"><caption>Time per repeated edit · median / p95 in µs</caption>
<thead><tr><th>Form</th><th>Status</th><th>Before</th><th>After</th></tr></thead>
<tbody>{"".join(edits)}</tbody></table></div>
<p>Each case uses 60 paired blocks of 100 synthetic edits on hidden forms with
immediate agent checks and a microtask yield. Neither version rewrote the DOM
for the repeated edit. The measurements exclude layout, painting, scrolling
and keyboard latency. The new behavior did not improve median edit times.</p></details>
<a href="account-alerts.json">Geometry, timings and module hashes</a></figure>"""


def kit_cache(report):
    """Show successful updates alongside the cost of versioned imports."""
    groups = []
    for route, label in (("ui-kit/#account", "Gallery"), ("ui/account.html", "Account guide")):
        rows = []
        sizes = []
        for key, caption in (("before", "Before"), ("after", "After")):
            runs = report["routes"][route][key]
            if len(runs) != 3 or len({r["decodedBytes"] for r in runs}) != 1:
                raise ValueError("Expected three stable script sizes per route")
            passed = sum(r["correct"] for r in runs)
            sizes.append(runs[0]["decodedBytes"])
            rows.append(f'<div class="plot-row"><span>{caption}</span>'
                        f'<svg width="100%" height="10" aria-hidden="true">'
                        f'<rect width="{100 * passed / len(runs):.2f}%" height="10" rx="3"/></svg>'
                        f'<span>{passed} of {len(runs)}</span></div>')
        groups.append(f'<div class="plot-group"><div class="plot-name">{label}</div>'
                      + "".join(rows) + f'<p>Scripts grew by {sizes[1]-sizes[0]:,} bytes '
                      f'({sizes[0]:,} to {sizes[1]:,}).</p></div>')
    return f"""<h2 id="kit-cache">Do returning visitors get the fix?</h2>
<figure class="wasm-plot">
<figcaption><span>Chromium 156 · warm browser cache</span>
<strong>Correct validation after an update</strong></figcaption>
<div class="plot-key">Successful visits out of three · more is better</div>
<div class="trace-grid seek-grid">{"".join(groups)}</div>
<p>Enter a valid email, then replace it with “malformed” while the password is empty.
Older cached scripts missed the new email error. Now a change to a component
or its dependencies gives the browser a new URL.</p>
<details><summary>How did we simulate an update?</summary>
<p>Each trial loaded d7eaa84, then served abf5f90 or the versioned build at
the same address. The local server let Chromium reuse scripts for one hour
and always refreshed HTML. Actual hosting policies vary. A pass requires
the error message, accessibility state and agent state to agree at every edit.</p>
<p>Sizes include all decoded JavaScript bodies, even cache hits.
Request counts stayed at 26 for the gallery and six for the guide.</p>
<a href="kit-cache.json">View all 12 visits</a></details></figure>"""


def showcase(report):
    groups = []
    for key, label in (("repeatRedraws", "Repeat tab clicks · redraws"),
                       ("hiddenRedraws", "Inactive dashboard · redraws"),
                       ("frameHashes", "Closed details · hash calls")):
        bars = []
        for phase, caption in (("before", "Before"), ("after", "After")):
            runs = [row for variant in ("scalar", "auto") for row in report[variant][phase]]
            if len(runs) != 6 or {r["variant"] for r in runs} != {"scalar", "simd128"}:
                raise ValueError("Missing Showcase samples")
            values = {r[key] for r in runs}
            if len(values) != 1 or any(r["frameCount"] != 40 for r in runs):
                raise ValueError("Showcase counts differ across trials")
            value = values.pop()
            if type(value) is not int or not 0 <= value <= 40:
                raise ValueError("Unexpected Showcase chart range")
            bars.append(f'<div class="plot-row"><span>{caption}</span>'
                        f'<svg width="100%" height="10" aria-hidden="true">'
                        f'<rect width="{value * 2.5}%" height="10" rx="3"/></svg>'
                        f'<span>{value}</span></div>')
        groups.append(f'<div class="plot-group"><div class="plot-name">{label}</div>'
                      + "".join(bars) + "</div>")
    return f"""<h2 id="showcase-work">What happens when the editor stays open?</h2>
<figure class="wasm-plot">
<figcaption><span>Chromium 156 · Scalar and SIMD128</span>
<strong>Work per editor session</strong></figcaption>
<div class="plot-key">Calls or redraws · 0 to 40 · fewer is better</div>
<div class="trace-grid">{"".join(groups)}</div>
<p>Reactivating the selected tab leaves the canvas alone. Dashboard commands
are unavailable in the editor. Open frame details to enable framebuffer hashing.</p>
<details><summary>What did we count?</summary>
<p>Each trial selected the editor, clicked its tab 20 more times and attempted one
sidebar toggle. We stepped the renderer at simulated 16 ms intervals and counted redraws.
The last group counts automatic hash calls during 40 theme changes. All 40 frames
still rendered in both builds. The final 32-bit framebuffer hashes agreed.</p>
<p>Three fresh sessions per variant and build gave the same counts.
The baseline was f71c685. This measures browser and WASM work, not GPU time.</p>
<a href="showcase.json">View the 12 samples</a></details></figure>"""


def table_seek(report):
    """Compare reached WASM memory sizes separately from seek and redraw timing."""
    from statistics import median

    groups, timings = [], []
    for count, label in ((1, "One canvas"), (4, "Four canvases")):
        bars = []
        for phase, caption in (("before", "Before"), ("after", "After")):
            values = {run["memoryBytes"][count - 1] for variant in report["variants"].values()
                      for run in variant[phase]["runs"]}
            if len(values) != 1 or not 0 < min(values) <= 128 * 1048576:
                raise ValueError("Review table memory scale and trial consistency")
            mib = values.pop() / 1048576
            bars.append(f'<div class="plot-row"><span>{caption}</span>'
                        f'<svg width="100%" height="10" aria-hidden="true">'
                        f'<rect width="{100*mib/128:.3f}%" height="10" rx="3"/></svg>'
                        f'<span>{mib:g} MiB</span></div>')
        groups.append(f'<div class="plot-group"><div class="plot-name">{label}</div>'
                      + "".join(bars) + "</div>")
    for variant in ("scalar", "simd128"):
        for phase in ("before", "after"):
            runs = report["variants"][variant][phase]["runs"]
            samples = sorted(t for run in runs for t in run["seekAndStepUs"])
            if len(runs) != 4 or len(samples) != 256 or min(samples) < 0:
                raise ValueError("Incomplete table jump report")
            timings.append(f'<tr><th scope="row">{variant.upper()} · {phase}</th>'
                           f'<td>{median(samples)/1000:.2f}</td><td>{samples[243]/1000:.2f}</td></tr>')
    return f"""<h2 id="table-seek">How much memory does a 100,000-row table use?</h2>
<figure class="wasm-plot">
<figcaption><span>Chromium 156 · Scalar and SIMD128 · GSAP enabled</span>
<strong>WASM linear memory after mounting</strong></figcaption>
<div class="plot-key">Whole module · 0 to 128 MiB · less is better</div>
<div class="trace-grid seek-grid">{"".join(groups)}</div>
<p>Each demo uses fixed-height rows in their original order. It can calculate
positions without allocating a height or sort index for each record.
Four 800 × 500 canvases in one module used 7.75 MiB less linear memory.
This includes the renderer and other demo state. It excludes browser memory.</p>
<details><summary>Jump and redraw timing</summary>
<div class="table-wrap"><table><caption>DataTable · milliseconds per update</caption>
<thead><tr><th>Build</th><th>Median</th><th>p95</th></tr></thead>
<tbody>{"".join(timings)}</tbody></table></div>
<p>Four alternating pairs of fresh modules per variant. Each trial discarded
16 warmups and timed 64 jumps to the same rows via relative wheel deltas
on b6ce1a0 and absolute offsets after the change. Each jump includes a C
frame step, excluding canvas presentation. Median times held steady.
Tail timings varied in both directions with a 0.1 ms browser clock.</p>
<p>Check the <a href="../components/data-table/">inventory</a> or
<a href="../showcase/#scene=table">jump to a row</a> in the responsive demo.
The inventory was used for timing because its content stayed the same.</p>
<a href="table-seek.json">Memory, frame hashes and all 1,024 samples</a></details></figure>"""


def table_cells(report):
    """Count DOM changes separately from the wall cost of updating a frame."""
    from statistics import median

    rows = []
    for target in ("scalar", "simd128"):
        for phase, version in (("before", "Baseline"), ("after", "With cells")):
            runs = [r for r in report[phase]["runs"] if r["variant"] == target]
            if len(runs) != 4 or {r["cells"] for r in runs} != {76 if phase == "after" else 0}:
                raise ValueError("Unexpected table coverage")
            times = []
            for kind in ("pixel", "row", "jump"):
                values = [v for r in runs for v in r["samples"][kind]["times"]]
                if len(values) != 48 or min(values) < 0:
                    raise ValueError("Missing table mirror timings")
                times.append(f"<td>{median(values)/1000:.3f}</td>")
            rows.append(f"<tr><th scope='row'>{target.upper()} · {version}</th>{''.join(times)}</tr>")
    groups = []
    for key, label in (("pixel", "One pixel"), ("row", "One row"), ("jump", "Distant row")):
        counts = {r["samples"][key]["mutations"] for r in report["after"]["runs"]}
        if len(counts) != 1 or max(counts) > 2000:
            raise ValueError("Review table mutation scale")
        count = counts.pop()
        groups.append(f'<div class="plot-group"><div class="plot-name">{label}</div>'
                      f'<div class="plot-row"><span>Changes</span>'
                      f'<svg width="100%" height="10" aria-hidden="true">'
                      f'<rect width="{count/20:.3f}%" height="10" rx="3"/></svg>'
                      f'<span>{count:,}</span></div></div>')
    return f"""<h2 id="table-cells">Initial cost of cell accessibility</h2>
<figure class="wasm-plot">
<figcaption><span>Chromium 156 · 800 × 500 · 100,000 rows</span>
<strong>Changes to the accessible table during 96 scroll steps</strong></figcaption>
<div class="plot-key">Child list mutation records · 0 to 2,000 per trial</div>
<div class="trace-grid">{"".join(groups)}</div>
<p>The <a href="../showcase/#scene=table">table</a> starts with 76 visible data cells.
Small scrolls keep overlapping rows. In this earlier build a distant jump replaced the visible rows.
The previous build exposed no cells, so its zero mutations are not a performance target.</p>
<details><summary>Compare frame times with and without cell data</summary>
<div class="table-wrap"><table><caption>Median batch average in milliseconds per update</caption>
<thead><tr><th>Build</th><th>Pixel</th><th>Row</th><th>Jump</th></tr></thead>
<tbody>{"".join(rows)}</tbody></table></div>
<p>Four alternating pairs per variant, baseline 4780c75. Each session ran eight warmups
and 12 batches of eight updates per pattern. The jump stride was 7,919 rows with wraparound.
Times cover the property write, WASM step, canvas pixel upload and synchronous DOM updates.
They exclude browser paint and screen reader speech. Final frame hashes matched.</p>
<a href="table-cells.json">Inspect timings, mutations and linear memory</a></details></figure>"""


def _inventory_bars(bars, precision=1):
    maximum = max(v for _, _, v in bars)
    groups = []
    for i in (0, 2):
        pair = ''.join(f'<div class="plot-row"><span>{label}</span>'
                       f'<svg aria-hidden="true" width="100%" height="10">'
                       f'<rect width="{100*v/maximum:.3f}%" height="10" rx="3"/></svg>'
                       f'<span>{v:,.{precision}f}</span></div>' for _, label, v in bars[i:i+2])
        groups.append(f'<div class="plot-group"><div class="plot-name">{bars[i][0]}</div>{pair}</div>')
    return '<div class="trace-grid">' + ''.join(groups) + '</div>'


def table_jumps(report):
    """Compare two builds that expose the same inventory cells."""
    from statistics import median

    rows, bars = [], []
    for variant in ("scalar", "simd128"):
        for phase, label in (("before", "Rebuild"), ("after", "Reuse")):
            runs = [r for r in report[phase]["runs"] if r["variant"] == variant]
            if len(runs) != 4 or any((r["cells"], r["width"], r["height"]) != (76, 800, 500)
                                     for r in runs):
                raise ValueError("Unexpected accessible inventory workload")
            times = []
            for kind in ("pixel", "row", "jump"):
                batches = [v for r in runs for v in r["samples"][kind]["times"]]
                if len(batches) != 48 or min(batches) <= 0:
                    raise ValueError("Invalid timing series")
                times.append(median(batches))
            bars.append((variant.upper(), label, times[-1]))
            rows.append(f'<tr><th scope="row">{variant.upper()} · {label}</th>'
                        + ''.join(f'<td>{v:,.1f}</td>' for v in times) + '</tr>')
    return f"""<h2 id="table-jumps">Jumping across 100,000 rows</h2>
<figure class="wasm-plot">
<figcaption><span>Chromium 156 · 800 × 500 · 76 visible data cells</span>
<strong>Time to jump 7,919 rows in the accessible inventory</strong></figcaption>
<div class="plot-key">Microseconds per update · lower is faster · shared scale</div>
{_inventory_bars(bars)}
<p>Both versions expose the same cells. When the new rows have no overlap and the
layout and row count stay fixed, GPUI-C updates IDs, text and attributes in place.
Smaller moves keep any rows still in view. <a href="../showcase/#scene=table">Try the table</a>.</p>
<details><summary>Compare small scrolls and jumps</summary>
<div class="table-wrap"><table><caption>Median of 48 batch averages in microseconds</caption>
<thead><tr><th>Strategy</th><th>Pixel</th><th>Row</th><th>Jump</th></tr></thead>
<tbody>{''.join(rows)}</tbody></table></div>
<p>Four alternating pairs per variant against 02c1888. After eight warmups, each session
timed 12 batches of eight updates including WASM, pixel upload and DOM work.
The jump wraps around. Browser paint and speech are excluded. Frame hashes matched.
We counted mutations in a separate replay. Earlier tests timed with an observer active.</p>
<a href="table-jumps.json">Download timings and DOM write counts</a></details></figure>"""


def table_lookup(report):
    from statistics import median

    bars = []
    for variant in ("scalar", "simd128"):
        runs = [r for r in report["runs"] if r["variant"] == variant]
        if len(runs) != 4 or any((r["rows"], r["lookupsPerBlock"]) != (19, 2432) for r in runs):
            raise ValueError("Unexpected lookup workload")
        for key, label in (("dom", "Selector"), ("direct", "Direct")):
            times = [t for run in runs for t in run[key]]
            if len(times) != 48 or min(times) <= 0:
                raise ValueError("Invalid lookup timings")
            bars.append((variant.upper(), label, median(times)))
    return f"""<h2 id="table-lookup">Finding a visible cell</h2>
<figure class="wasm-plot">
<figcaption><span>Chromium 156 · 19 visible rows · Status column</span>
<strong>Read the same cell by selector or by row and field</strong></figcaption>
<div class="plot-key">Median microseconds per lookup · lower is faster · shared scale</div>
{_inventory_bars(bars, 2)}
<p>The selector path finds an element by a prepared ID selector and calls <code>inspect</code>.
The direct path calls <code>inspectTableCell</code> with a row number and field.
Both return the same ID, label, bounds, state and pixel sample.
<a href="../components/data-table/#cell-inspection">Read a cell in JavaScript</a>.</p>
<details><summary>How we measured lookup time</summary>
<p>Four pages per variant, two warmup pairs then twelve alternating pairs per page.
Each block reads 19 cells 128 times. Bars show the median of 48 block averages.
This measures local JavaScript calls on a painted table. It excludes scrolling,
remote agent communication and browser rendering.</p>
<a href="table-lookup.json">Download lookup samples</a></details></figure>"""


def table_scroll(first, second):
    from statistics import median

    bars, rows = [], []
    for variant in ("scalar", "simd128"):
        for phase, label in (("before", "Previous"), ("after", "Reuse")):
            runs = [r for report in (first, second) for r in report[phase]["runs"]
                    if r["variant"] == variant]
            if len(runs) != 8 or any(r["cells"] != 76 for r in runs):
                raise ValueError("Unexpected scroll coverage")
            times = []
            for kind in ("pixel", "row", "jump"):
                batches = [v for r in runs for v in r["samples"][kind]["times"]]
                if len(batches) != 96 or min(batches) <= 0:
                    raise ValueError("Invalid scroll timings")
                times.append(median(batches))
            bars.append((variant.upper(), label, times[1]))
            rows.append(f'<tr><th scope="row">{variant.upper()} · {label}</th>'
                        + ''.join(f'<td>{v:,.1f}</td>' for v in times) + '</tr>')
    reads = []
    for phase in ("before", "after"):
        counts = {r["samples"]["row"]["idReads"] for r in second[phase]["runs"]}
        if len(counts) != 1:
            raise ValueError("Inconsistent inventory ID reads")
        reads.append(counts.pop())
    return f"""<h2 id="table-scroll">Scrolling one row at a time</h2>
<figure class="wasm-plot">
<figcaption><span>Chromium 156 · 800 × 500 · 24 pixels per step</span>
<strong>Time to advance one row while keeping visible cells accessible</strong></figcaption>
<div class="plot-key">Median microseconds per update · lower is faster · shared scale</div>
{_inventory_bars(bars)}
<p>Across 96 steps, reusing the rows still in view cut WASM ID reads from
{reads[0]:,} to {reads[1]:,}. Distant jumps share no rows and took longer in this sample.</p>
<details><summary>Compare all three scroll distances</summary>
<div class="table-wrap"><table><caption>Median batch averages in microseconds</caption>
<thead><tr><th>Build</th><th>Pixel</th><th>Row</th><th>Jump</th></tr></thead>
<tbody>{''.join(rows)}</tbody></table></div>
<p>Eight alternating pairs per variant against 3a6d585. Each pattern used eight warmups
and 12 batches of eight updates per page. Timings include the WASM step, pixel upload
and mirror updates. We counted ID reads in an untimed replay of the second run.
Browser paint and speech are excluded.</p>
<a href="table-scroll-first.json">First run</a> · <a href="table-scroll.json">Second run and ID counts</a>
</details></figure>"""


def inventory_profile(*reports):
    """Keep wall time separate from the independently instrumented replay."""
    from statistics import median

    bars, rows, reads, writes = [], [], [], []
    for variant in ("scalar", "simd128"):
        for phase, label in (("before", "Previous"), ("after", "Current")):
            runs = [r for report in reports for r in report[phase]["runs"] if r["variant"] == variant]
            if len(runs) != 8 or any((r["cells"], r["width"], r["height"]) != (76, 800, 500)
                                     for r in runs):
                raise ValueError("Unexpected jump trace")
            timings = []
            for key in ("pixel", "row", "jump"):
                times = [t for r in runs for t in r["samples"][key]["times"]]
                if len(times) != 96 or min(times) <= 0:
                    raise ValueError("Invalid frame measurements")
                timings.append(median(times))
            bars.append((variant.upper(), label, timings[-1]))
            for key in ("wasm", "present", "a11y"):
                profiles = [r["jumpProfile"] for r in runs]
                if any(p["framesPerBatch"] != 96 or len(p[key]) != 8 for p in profiles):
                    raise ValueError("Incomplete jump profile")
                timings.append(median(v / 96 for p in profiles for v in p[key]))
            for counts, key in ((reads, "idReads"), (writes, "attributes")):
                values = {r["samples"]["jump"][key] for r in runs}
                if len(values) != 1:
                    raise ValueError("Unexpected jump replay counts")
                counts.append(values.pop())
            rows.append((variant.upper(), label, timings))
    if reads[:2] != reads[2:] or writes[:2] != writes[2:]:
        raise ValueError("Inconsistent jump replay across WASM variants")

    def table(caption, headings, offset):
        body = ''.join(f'<tr><th scope="row">{variant} · {label}</th>'
                       + ''.join(f'<td>{v:,.1f}</td>' for v in times[offset:offset+3]) + '</tr>'
                       for variant, label, times in rows)
        return (f'<div class="table-wrap"><table><caption>{caption}</caption><thead><tr><th>Build</th>'
                + ''.join(f'<th>{h}</th>' for h in headings)
                + f'</tr></thead><tbody>{body}</tbody></table></div>')

    return f"""<h2 id="inventory-profile">Where does time go on a distant jump?</h2>
<figure class="wasm-plot">
<figcaption><span>Chromium 156 · 800 × 500 · 76 visible cells</span>
<strong>Jump 7,919 rows and refresh the accessible table</strong></figcaption>
<div class="plot-key">Median microseconds per update · lower is faster · shared scale</div>
{_inventory_bars(bars)}
<p>Each row supplies one ID. Cells keep their field numbers and take their accessible names
from text. Across 96 jumps, ID reads fell from {reads[0]:,} to {reads[1]:,} and attribute
writes from {writes[0]:,} to {writes[1]:,}.</p>
<p>Results varied between runs. The SIMD128 jump took longer in the first run and less time in the second. Scalar one-row scrolling took longer in both.</p>
<details><summary>Separate drawing, pixel upload and accessibility work</summary>
{table("Whole update by distance (µs)", ("Pixel", "Row", "Jump"), 0)}
{table("Distant jump replay by phase (µs)", ("WASM", "Upload", "Mirror"), 3)}
<p>WASM runs the C frame. Upload copies pixels into the canvas. Mirror synchronizes
the browser accessibility tree and agent attributes. The replay measures each phase
separately. These medians exclude callbacks and other overhead and cannot be added
to recover whole update times.</p>
<p>Eight alternating pairs per variant against 51afbb0. Each page measured 12 batches
of eight updates per distance after warmup. A separate replay timed eight batches of
96 jumps. Final frame hashes matched. Browser paint and screen reader speech are excluded.</p>
<a href="inventory-profile.json">First run</a> · <a href="inventory-repeat.json">Second run</a>
</details></figure>"""


def report_finder(report):
    search = report["search"]
    if search["matches"] != [1, 2, 4, 0] or len(search["block_ms_per_query"]) != 30:
        raise ValueError("Unexpected report finder workload")
    return f"""<h2 id="finder-cost">How fast is report search?</h2>
<figure class="wasm-plot">
<figcaption><span>Chromium 156 · {search['headings']} reports · 3,000 queries</span>
<strong>{search['median_ms']:.3f} ms per query at the median</strong></figcaption>
<p>The 95th percentile was {search['p95_ms']:.3f} ms. Both values describe block averages.
They include filtering, result links and agent metadata. They exclude browser layout and paint.</p>
<details><summary>Search terms and download size</summary>
<p>Each of 30 blocks repeated four searches 25 times after three warmup blocks.
Inventory, combobox, dialog and a missing term returned one, two, four and zero results.
The index uses the headings already on the page. Searching loads no WebAssembly.</p>
<p>Before adding this report, cold HTML, CSS and JavaScript grew by
{report['delta']['gzip_bytes']:,} bytes relative to 30033d4, estimated by compressing
each file separately with gzip level 9. Actual network transfer depends on the server.</p>
<a href="report-finder.json">Download measurements</a></details></figure>"""


def report_share(report):
    bars, rows = [], []
    for phase, name in (("before", "Previous"), ("after", "Current")):
        for run in report[phase]:
            count = run["total"]
            if count != 30 or run["history_mutations"] or len(run["samples_ms"]) != count:
                raise ValueError("Unexpected sharing workload")
            viewport = run["viewport"].replace("x", " × ")
            hits = run["correct"]
            bars.append(f'<div class="plot-row"><span>{name}</span>'
                        f'<svg aria-hidden="true" width="100%" height="10">'
                        f'<rect width="{100 * hits/count:.1f}%" height="10" rx="3"/></svg>'
                        f'<span>{hits} / {count}</span></div>')
            rows.append(f'<tr><th scope="row">{viewport} · {name}</th>'
                        f'<td>{run["median_ms"]:.1f}</td><td>{run["p95_ms"]:.1f}</td></tr>')
    groups = "".join(f'<div class="plot-group"><div class="plot-name">{size}</div>'
                     f'{bars[i]}{bars[i+2]}</div>'
                     for i, size in enumerate(("1360 × 900", "390 × 844")))
    return f"""<h2 id="report-sharing">Sharing a report after scrolling</h2>
<figure class="wasm-plot">
<figcaption><span>Chromium 156 · 5 destinations · 6 rounds per viewport</span>
<strong>How often did Copy link choose the visible report?</strong></figcaption>
<div class="plot-key">Correct links out of 30 · higher is better</div>
<div class="trace-grid">{groups}</div>
<p>Scroll to a report and press Copy link. The confirmation names the report.
If several headings share the last scroll position, select one in search to disambiguate.</p>
<details><summary>Time to prepare a link</summary>
<div class="table-wrap"><table><caption>Milliseconds from click to simulated clipboard request</caption>
<thead><tr><th>Viewport and build</th><th>Median</th><th>p95</th></tr></thead>
<tbody>{''.join(rows)}</tbody></table></div>
<p>Each test opened the inventory profile and scrolled to a different heading without
following a link. The previous build (bf1d031) kept copying the starting address.
Neither build changed browser history. Timing excludes scrolling, clipboard I/O and paint.</p>
<a href="report-share.json">Download fragments and timings</a></details></figure>"""


def task_reveal(report, setup):
    if report["tasks_js_sha256"] != setup["after_sha256"]:
        raise ValueError("Different task module builds")
    heap = setup["heap"]["median_bytes"]
    extra = (heap["after"] - heap["base"]) / 1024
    small, large = report["results"]
    if (small["rows"], small["next_clicks"], large["rows"]) != (600, 99, 1_000_000):
        raise ValueError("Unexpected task reveal workload")
    times = small["summary_ms"]
    last = large["summary_ms"]["reveal"]
    return '<h2 id="task-reveal">Jump to a task by key</h2>' + _figure(
        "Focus the same title on page 100",
        "Chromium 156 · 600 tasks · 6 cards per page · 12 paired rounds",
        "From the first card to t-594",
        [("99 Next clicks", times["next"]["median"]), ("One reveal", times["reveal"]["median"])],
        "ms",
        f'Both paths focus the title and force layout. With one million tasks, '
        f'one call to <code>board.reveal("t-999999")</code> took {last["median"]:.2f} ms '
        f'at the median and {last["p95"]:.2f} ms at p95. Only direct access was timed '
        'at that size. Both boards were already mounted with all tasks in To do. '
        'Moving or deleting earlier tasks can require a column scan. '
        'Timings exclude paint, user delays and deferred observers. '
        '<a href="../ui/tasks.html">Task board API</a> ·',
        "task-reveal") + f"""<p>In a separate test with 100,000 tasks and ten visible
cards, the new board retained about {extra:.0f} KiB more V8 heap after garbage collection
than 4f547ac. This includes the row positions used for direct access.
<a href="task-reveal-setup.json">Mount and heap samples</a></p>"""


def task_mutation(report, setup):
    builds = report["results"]
    if builds["after"]["tasks_js_sha256"] != setup["after_sha256"]:
        raise ValueError("Task mutation build mismatch")
    samples = report["samples"] * report["sessions"]
    labels = [("move", "Move last"), ("return", "Move back"), ("delete", "Delete"),
              ("undo", "Undo"), ("shifted_reveal", "Shifted jump")]
    groups = []
    for key, label in labels:
        bars = []
        scale = max(b["summary_ms"][key]["median"] for b in builds.values())
        for version, name in (("before", "Previous"), ("after", "Current")):
            if len(builds[version]["samples_ms"][key]) != samples:
                raise ValueError("Unexpected task sample count")
            times = builds[version]["summary_ms"][key]
            width = 100 * times["median"] / scale if scale else 0
            bars.append(f'<div class="plot-row"><span>{name}</span>'
                        f'<svg aria-hidden="true" width="100%" height="10">'
                        f'<rect width="{width:.2f}%" height="10" rx="3"/></svg>'
                        f'<span>{times["median"]:.2f} ms</span></div>')
        groups.append(f'<div class="plot-group"><div class="plot-name">{label}</div>'
                      f'{"".join(bars)}</div>')
    heap = setup["heap"]["median_bytes"]
    return f"""<h2 id="task-mutation">Editing a million-task board</h2>
<figure class="wasm-plot">
<figcaption><span>Chromium 156 · {samples} pairs · 6 cards per page</span>
<strong>What changes when the board checks the saved row first?</strong></figcaption>
<div class="plot-key">Median time · shorter is faster · each pair has its own scale</div>
<div class="trace-grid">{''.join(groups)}</div>
<p>Move the last task to In progress and back. Delete the second-to-last task and
undo. For the shifted jump, remove the first task and focus the title that moved
back one page. Both builds check order and focus after every step.</p>
<details><summary>Slow samples and memory</summary>
<div class="table-wrap"><table><caption>95th percentile in milliseconds</caption>
<thead><tr><th>Action</th><th>Previous</th><th>Current</th></tr></thead><tbody>
{''.join(f'<tr><th scope="row">{label}</th><td>{builds["before"]["summary_ms"][key]["p95"]:.2f}</td><td>{builds["after"]["summary_ms"][key]["p95"]:.2f}</td></tr>' for key, label in labels)}
</tbody></table></div>
<p>Four sessions alternate launch order against a1a222f. Times include synchronous
events and layout but exclude mount, deferred observers and paint. Larger shifts
can still require a scan. Array edits can still move later rows.</p>
<p>Separate 100,000-task test with ten visible cards. After forced garbage collection, median V8 heap added by
mounting was {heap["base"]:,.0f} bytes in the previous build and {heap["after"]:,.0f} bytes
in the current build. <a href="task-mutation-setup.json">Setup samples</a></p>
</details><a href="task-mutation.json">Download all timings</a></figure>"""


def task_focus(report):
    old, new = (report["results"][v] for v in ("before", "after"))
    n = report["samples"] * report["sessions"]
    rows = []
    for direction, label in (("move", "Move"), ("return", "Return")):
        for build, name in ((old, "old"), (new, "new")):
            if len(build["samples_ms"][direction]) != n:
                raise ValueError("Incomplete task focus samples")
            rows.append((label + " · " + name, build["summary_ms"][direction]["median"]))

    def total(build, metric):
        return sum(build["totals"][metric].values())

    return '<h2 id="task-focus">Keyboard focus across columns</h2>' + _figure(
        "Does the selector stay focused when the card moves?",
        f"Chromium 156 · five tasks · {n} round trips per build",
        "Change event through layout",
        rows, "ms",
        f'Focus losses fell from {total(old, "blur")} to {total(new, "blur")} across '
        f'{2*n} transfers. The board produced {total(new, "mutations")/(2*n):.0f} DOM mutation '
        f'records per transfer, down from {total(old, "mutations")/(2*n):.0f}. '
        'The last card moves into an empty column and back. Compared with 159d558, '
        'the new board uses <code>moveBefore</code> and skips unchanged writes. '
        'Older browsers may briefly lose focus. Times exclude paint and deferred observers. '
        '<a href="../ui/tasks.html">Try the board</a> ·', "task-focus")


def task_errors(report):
    n = report["cycles_per_build"]
    old, new = (report["results"][v] for v in ("before", "after"))
    groups = []
    for key, title in (("empty", "Empty save"), ("whitespace", "Only spaces"),
                       ("overlength", "121 letters"), ("corrected", "Corrected title")):
        bars = []
        for build, label in ((old, "Previous"), (new, "Current")):
            hits = build["correct"][key]["both"]
            if not 0 <= hits <= n or len(build["samples_ms"]) != n:
                raise ValueError("Unexpected task validation workload")
            bars.append(f'<div class="plot-row"><span>{label}</span>'
                        f'<svg aria-hidden="true" width="100%" height="10">'
                        f'<rect width="{100 * hits/n:.2f}%" height="10" rx="3"/></svg>'
                        f'<span>{hits} / {n}</span></div>')
        groups.append(f'<div class="plot-group"><div class="plot-name">{title}</div>'
                      f'{"".join(bars)}</div>')
    before, after = old["summary_ms"], new["summary_ms"]
    return f"""<h2 id="task-errors">Task title errors during correction</h2>
<figure class="wasm-plot">
<figcaption><span>Chromium 156 · {n} edit cycles per build</span>
<strong>Do the field and agent both report the right state?</strong></figcaption>
<div class="plot-key">Correct checks · higher is better</div>
<div class="trace-grid">{''.join(groups)}</div>
<p>Save a blank title, type three spaces, enter 121 letters, then correct and save.
The test checks the linked alert, ARIA state and agent invalid flag after each step.
The previous build (4887e76) cleared the error on the first keystroke.</p>
<p>The full cycle took {before["median"]:.2f} ms before and {after["median"]:.2f} ms
after at the median. The 95th percentile went from {before["p95"]:.2f} to
{after["p95"]:.2f} ms. Includes checks and forced layout, excludes paint and
deferred observers. <a href="../ui/tasks.html">Try the task board</a> ·
<a href="task-errors.json">Raw checks and timings</a></p></figure>"""


def field_codes(report):
    before, after = (report["results"][v] for v in ("before", "after"))
    n = report["cycles_per_build"]
    bars = []
    for build, label in ((before, "Previous"), (after, "Current")):
        counts = build["counts"]
        hits, total = counts["matched"], counts["invalid"]
        if total != n * 5 or counts["valid"] != n * 3 or counts["cleared"] != counts["valid"]:
            raise ValueError("Incomplete field code workload")
        bars.append(f'<div class="plot-row"><span>{label}</span>'
                    f'<svg aria-hidden="true" width="100%" height="10">'
                    f'<rect width="{100 * hits/total:.1f}%" height="10" rx="3"/></svg>'
                    f'<span>{hits} / {total}</span></div>')
    old, new = (v["summary_ms"]["cycle"] for v in (before, after))
    return f"""<h2 id="field-codes">Reading validation codes from login fields</h2>
<figure class="wasm-plot">
<figcaption><span>Chromium 156 · {n} login cycles per build</span>
<strong>Can an agent read the error directly on the input?</strong></figcaption>
<div class="plot-key">Invalid fields with matching codes · higher is better</div>
<div class="plot-group">{''.join(bars)}</div>
<p>Both builds identified the same errors through <code>errors()</code>.
The previous build (230bb06) omitted the code from the login input itself.
The current build exposes <code>data-gpui-error</code> only while the field
has an error. All {n*3} valid field checks found the attribute absent.</p>
<details><summary>Cost of validation and correction</summary>
<p>Submit blank fields, enter a malformed email, then correct the email and password.
Median time changed from {old["median"]:.2f} to {new["median"]:.2f} ms and p95
from {old["p95"]:.2f} to {new["p95"]:.2f} ms. Each cycle sums four actions through
layout, excluding mount, checks, deferred observers and paint.</p></details>
<a href="../ui/account.html#agents">Account API</a> ·
<a href="field-codes.json">Raw timings and counts</a></figure>"""


def period_keys(report):
    before, after = (report["results"][v] for v in ("before", "after"))
    old, new = (v["summary_ms_per_key"] for v in (before, after))
    batches = report["sessions"] * report["samples"]
    return '<h2 id="period-keys">Date range picker keyboard navigation</h2>' + _figure(
        "How quickly does focus move between days?",
        f'Chromium {report["chromium"].split(".")[0]} · {batches} batches of {report["keys_per_batch"]} keys per build',
        "Time per arrow key through layout",
        [(report["baseline"], old["median"] * 1000), ("#138", new["median"] * 1000)], "µs",
        f'In February 2024, each arrow used to rewrite tab order on all {before["writes_per_key"]:g} days. '
        f'Now it updates just {after["writes_per_key"]:g} buttons, the previous day and the new one. '
        f'The median fell, but the 95th percentile rose from {old["p95"]*1000:g} to {new["p95"]*1000:g} µs. '
        'Both statistics use batch averages. Synthetic keys stay within one month and exclude paint, '
        'deferred observers and device input latency. <a href="../ui/date-range-picker.html">Try the picker</a> ·',
        "period-keys")


def period_months(report):
    old, new = (report["results"][key]["summary_ms_per_key"] for key in ("before", "after"))
    batches = report["sessions"] * report["samples"]
    retired = sum(report["results"]["after"]["retired_ids_checked"])
    return '<h2 id="period-months">Changing months with the keyboard</h2>' + _figure(
        "How long does it take to replace a month?",
        f'Chromium {report["chromium"].split(".")[0]} · {batches} batches of {report["keys_per_batch"]} keys per build',
        "Time per Page Down or Page Up through layout",
        [(report["baseline"], old["median"]), ("#139", new["median"])], "ms",
        'Each batch moves from January to December 2024 and back. New buttons start from a template '
        'and receive fresh date labels and IDs. '
        f'The 95th percentile of batch averages was {old["p95"]:.3f} ms before and {new["p95"]:.3f} ms after. '
        f'Separate checks confirmed focus and rejected {retired:,} lookups for days from the previous month. '
        'Synthetic keys exclude device latency, deferred observers and paint. '
        '<a href="../ui/date-range-picker.html">Try the picker</a> ·', "period-months")


def theme_restore(report, *, history=False):
    old, new = (report["results"][v] for v in ("before", "after"))
    count = report["sessions"] * report["samples"] * report["restores_per_batch"]
    if history:
        out = ('<h2 id="theme-history">Returning to a page after changing themes</h2>'
               '<p>When both stores reject a write, the page keeps the choice in memory. '
               'If another page in the tab later saves a new session choice, Back should show '
               'that newer choice. The Chromium test checked both cases with a real restored page.</p>'
               '<p>Theme and history checks also passed on Linux with '
               'Firefox 153 and WebKit 26.5 (Actions run 52704897354). '
               'The timings below measure synthetic Chromium events only.</p>')
    else:
        out = '<h2 id="theme-restore">Restoring a saved theme</h2>'
    for key, label in (("core", "Core documentation"), ("reference", "UI Kit reference")):
        a, b = old[key], new[key]
        x, y = a["summary_ms_per_restore"], b["summary_ms_per_restore"]
        out += _figure(
            label, f'Chromium {report["chromium"].split(".")[0]} · {count:,} synthetic events per build',
            "Time per unchanged theme restore",
            [(report["baseline"], x["median"] * 1000), ("#162" if history else "#148", y["median"] * 1000)], "µs",
            f'DOM mutations per event went from {a["mutations_per_restore"]:g} to {b["mutations_per_restore"]:g}. '
            f'The 95th percentile of batch averages was {x["p95"]*1000:g} µs before and {y["p95"]*1000:g} µs after. '
            'The isolated header receives a persisted pageshow with the same dark preference. '
            'Timing excludes navigation, layout and paint.', "theme-history" if history else "theme-reconcile", series=key)
    return out + (f'<p>The shared script grew from {old["bytes"]:,} to {new["bytes"]:,} bytes before compression. '
                  'When a theme cannot be saved permanently, the tab keeps a temporary choice. '
                  'On return, a changed saved preference takes priority. This test measures the common path without a temporary choice.</p>')


def kit_drawer(report):
    old, new = (report["results"][v] for v in ("before", "after"))
    count = report["batches"] * report["clicks_per_batch"]
    a, b = old["summary_ms_per_click"], new["summary_ms_per_click"]
    return '<h2 id="kit-drawer">Mobile navigation while the menu is closed</h2>' + _figure(
        "Does a click in the page update the closed menu?",
        f'Chromium {report["chromium"].split(".")[0]} · {count:,} synthetic clicks per build',
        "Time per click on the account page",
        [("af8f7be", a["median"] * 1000), ("#143", b["median"] * 1000)], "µs",
        f'The menu received {old["mutations_total"]:,} DOM writes before and {new["mutations_total"]:,} after. '
        f'The 95th percentile of batch averages went from {a["p95"]*1000:g} to {b["p95"]*1000:g} µs. '
        'The test creates and dispatches clicks on the main element at 390 × 790. '
        'It excludes menu opening, touch input, layout and paint. '
        '<a href="../ui/account.html">Try mobile navigation</a> ·', "kit-drawer")


def core_drawer(report):
    bars = []
    for key, title in (("before", "7a88196"), ("after", "#144")):
        rows = report["results"][key]["viewports"]
        heights = [h for row in rows if row["zoom"] == 100 for h in row["header_heights"].values()]
        if len(rows) != 12 or len(heights) != 18:
            raise ValueError("Incomplete mobile header measurements")
        hits = sum(h >= 44 for h in heights)
        bars.append(f'<div class="plot-row"><span>{title}</span>'
                    f'<svg aria-hidden="true" width="100%" height="10">'
                    f'<rect width="{100*hits/len(heights):.1f}%" height="10" rx="3"/></svg>'
                    f'<span>{hits} / {len(heights)}</span></div>')
    overlap = [max(0, -min(row["offset"] for row in report["results"][v]["viewports"]))
               for v in ("before", "after")]
    return f"""<h2 id="core-drawer">Mobile documentation navigation</h2>
<figure class="wasm-plot">
<figcaption><strong>How tall are the header controls?</strong>
<span>Chromium {report["chromium"].split(".")[0]} · Android guide in a browser</span></figcaption>
<div class="plot-key">Targets at least 44 CSS pixels tall · higher is better</div>
<div class="plot-group"><div class="plot-name">Menu, search and theme at default text size</div>{"".join(bars)}</div>
<p>Each control was measured at 320, 390 and 568 pixels wide in light and dark themes.
Including a second pass at 200% root font size, the largest overlap between the header
and navigation fell from {overlap[0]:g} to {overlap[1]:g} CSS pixels.
These are desktop browser layout measurements. They exclude physical device input and timing.
<a href="../platforms/android/">Open the guide</a> · <a href="core-drawer.json">Raw measurements (JSON)</a></p>
</figure>"""


def docs_search(report, dispatch):
    if not report["layout_per_input"] or dispatch["layout_per_input"]:
        raise ValueError("Search timing scopes reversed")
    before, after = (report["results"][k]["workloads"] for k in ("before", "after"))
    rows = [("typing", "Type “data table”"), ("deletes", "Delete one character at a time"),
            ("aliases", "Change case or separators"), ("misses", "Edit a query with no results")]
    bars = _input_bars(before, after, rows, "e28191b", "#146")
    return f"""<h2 id="docs-search">Searching the documentation</h2>
<figure class="wasm-plot">
<figcaption><strong>How quickly do results update as you type?</strong>
<span>Chromium {report["chromium"].split(".")[0]} · {report["batches"]} paired batches per task</span></figcaption>
<div class="plot-key">Median time per input through layout · shorter is faster</div>
{bars}
<p>With the index loaded, each input updates the results and agent metadata before a layout check.
Equivalent spellings keep the same links. Repeated misses reuse the empty state.
The charts use batch averages and exclude network, device input and paint.
<a href="docs-search-layout.json">Raw samples with layout</a> ·
<a href="docs-search.json">Separate run without forced layout</a></p>
</figure>"""


def _input_bars(before, after, rows, baseline, candidate):
    maximum = max(data[k]["summary_ms_per_input"]["median"] for k, _ in rows for data in (before, after))
    groups = []
    for key, name in rows:
        bars = []
        for data, label in ((before, baseline), (after, candidate)):
            value = data[key]["summary_ms_per_input"]["median"]
            bars.append(f'<div class="plot-row"><span>{label}</span>'
                        f'<svg aria-hidden="true" width="100%" height="10">'
                        f'<rect width="{100*value/maximum:.2f}%" height="10" rx="3"/></svg>'
                        f'<span>{1000*value:.1f} µs</span></div>')
        groups.append(f'<div class="plot-group"><div class="plot-name">{name}</div>{"".join(bars)}</div>')
    return "".join(groups)


def report_updates(report):
    before, after = (report["results"][k]["workloads"] for k in ("before", "after"))
    rows = [("typing", "Type “dashboard”"), ("deletes", "Delete back to an empty field"),
            ("equivalent", "Change case, spaces or punctuation"), ("misses", "Edit an unmatched query")]
    bars = _input_bars(before, after, rows, "f1bba44", "#147")
    return f"""<h2 id="report-updates">Searching performance reports</h2>
<figure class="wasm-plot">
<figcaption><strong>How fast does this page filter reports?</strong>
<span>Chromium {report["chromium"].split(".")[0]} · {report["batches"]} paired batches per task</span></figcaption>
<div class="plot-key">Median time per input through layout · shorter is faster</div>
{bars}
<p>Both versions searched the same report list. Typing “dashboard” one character at a time
created {before["typing"]["links_created"]} links in the original finder and
{after["typing"]["links_created"]} in the updated finder during a separate warm pass.
The finder now keeps one link per visited report and reuses it when the report matches again.</p>
<p>Each sample averages input events, agent updates and layout over three runs.
These desktop measurements exclude screen painting, physical keyboards and network time.
<a href="report-updates.json">Raw samples and link counts (JSON)</a></p>
</figure>"""


def gallery_fields(report):
    old, new = (report["results"][v]["summary_us"] for v in ("before", "after"))
    out = '<h2 id="gallery-fields">Resetting gallery fields</h2>'
    for key, label, note in (
        ("reset", "Reset all 14 fields", "Reset now refreshes agent metadata once after all defaults are restored."),
        ("number", "Edit the quantity", "The input receives a valid quantity before each reset.")):
        a, b = old[key], new[key]
        out += _figure(
            label, f'Chromium {report["chromium"].split(".")[0]} · {report["batches"]} paired batches',
            "Synchronous work per operation",
            [("06717c3", a["median"]), ("#149", b["median"])], "µs",
            f'{note} The p95 of batch averages changed from {a["p95"]:g} to {b["p95"]:g} µs. '
            'Isolated HTML controls exclude deferred observers, layout and paint.', "gallery-fields", series=key)
    return out + '<p><a href="../ui-kit/#example-number-input">Try the quantity field</a></p>'


def code_paste(report):
    old, new = (report["results"][v]["summary_us"] for v in ("before", "after"))
    out = '<h2 id="code-paste">Pasting a formatted code</h2>'
    for key, label in (("formatted", "Six digits with separators"),
                       ("long", f'Same code followed by {report["extra_digits"]:,} extra digits')):
        a, b = old[key], new[key]
        out += _figure(
            label, f'Chromium {report["chromium"].split(".")[0]} · {report["batches"]} paired batches',
            "Synthetic paste into a fully selected field",
            [("59697c3", a["median"]), ("#150", b["median"])], "µs",
            f'The p95 of batch averages changed from {a["p95"]:g} to {b["p95"]:g} µs. '
            'Timing includes synchronous input handling and excludes system clipboard access and paint.',
            "code-paste", series=key)
    return out + """<p>The filter stops once six digits fit. Reading the supplied text can still
take longer for large inputs. <a href="../ui-kit/#example-otp-input">Try a sample code</a></p>"""


def otp_input(report):
    samples = report["summary_us"]
    rows = [("inspect", "State"), ("bounds_colors", "With style")]
    figures = _figure(
        "Reading a masked field", f'Chromium {report["chromium"].split(".")[0]} · {report["batches"]} batches',
        "Agent inspection with a clean layout",
        [(label, samples[key]["median"]) for key, label in rows], "µs",
        "State includes focus and completion. The second call also requests bounds and computed colors. "
        "Neither returns the code. Paint and deferred observers are excluded.", "otp-input")
    cycle = samples["mount_destroy"]
    return f"""<h2 id="otp-input">One-time code field</h2>{figures}
<p>Mounting and removing the component took a median {cycle["median"]:.2f} µs per cycle
with a p95 of {cycle["p95"]:.2f} µs across batch averages.
<a href="../ui/otp-input.html">Try the field</a> · <a href="../ui/otp-input.zip">Download the example</a></p>"""


def otp_edits(report):
    old, new = (report["results"][v]["summary_us"] for v in ("before", "after"))
    out = '<h2 id="otp-edits">Editing a verification code</h2>'
    for key, title in (("typing", "Type six digits"), ("invalid", "Edit and erase a partial code after a required error")):
        a, b = old[key], new[key]
        out += _figure(
            title, f'Chromium {report["chromium"].split(".")[0]} · {report["batches"]} paired batches',
            "Time per edit, including agent updates",
            [("7ff2aeb", a["median"]), ("#152", b["median"])], "µs",
            f'The p95 of batch averages changed from {a["p95"]:.2f} to {b["p95"]:.2f} µs. '
            'The test assigns a value, dispatches input and waits for microtasks. '
            'It excludes keyboard latency and paint.', "otp-edits", series=key)
    return out + '<p><a href="../ui/otp-input.html">Check a sample format offline</a></p>'


def split_resize(report):
    summary = report["summary_us"]
    change, same = summary["change"], summary["same"]
    return '<h2 id="split-resize">Resizing two panels</h2>' + _figure(
        "Changing the first panel’s width",
        f'Chromium {report["chromium"].split(".")[0]} · {report["batches"]} batches · 900 px host',
        "Time per call including layout",
        [("New width", change["median"]), ("Same width", same["median"])], "µs",
        f'The first sequence sweeps from 30% to 60% twice. The second repeats 45%. '
        f'The p95 of batch averages was {change["p95"]:.2f} µs and {same["p95"]:.2f} µs respectively. '
        f'An unchanged call produced {report["audit"]["same"]["mutations_per_call"]:g} DOM mutations. '
        'The test reads the panel width after each call. It excludes pointer delivery, deferred observers and paint.',
        "split-resize") + '<p><a href="../ui/split-layout.html">Try the adjustable layout</a></p>'


def range_input(report):
    out = '<h2 id="range-input">Updating a price range</h2>'
    for case, title in (("change", "Moving the range handles"), ("same", "Repeating the same values")):
        old, new = [report["results"][v] for v in ("before", "after")]
        a, b = old["summary_us"][case], new["summary_us"][case]
        out += _figure(
            title, f'Chromium {report["chromium"].split(".")[0]} · {report["batches"]} paired batches'
            f' × {report["events_per_batch"]} events',
            "Time per input including agent updates",
            [("990462d", a["median"]), ("#157", b["median"])], "µs",
            f'The p95 of batch averages changed from {a["p95"]:.2f} to {b["p95"]:.2f} µs. '
            f'DOM mutations per event went from {old["audit"][case]["mutations_per_event"]:g} '
            f'to {new["audit"][case]["mutations_per_event"]:g}. '
            'The test assigns native slider values and dispatches input events. '
            'It includes callbacks and microtasks, excluding pointer delivery, forced layout and paint.',
            "range-input", series=case)
    return out + '<p><a href="../ui/range-slider.html">Try the price range</a></p>'


def rating_input(report):
    before, after = [report["results"][v]["summary_us"]["change"] for v in ("before", "after")]
    return '<h2 id="rating-input">Selecting a star rating</h2>' + _figure(
        "Changing the selected radio",
        f'Chromium {report["chromium"].split(".")[0]} · {report["batches"]} paired batches'
        f' × {report["events_per_batch"]} changes',
        "Time per selection including agent updates",
        [(report["baseline"], before["median"]), ("#158", after["median"])], "µs",
        f'The p95 of batch averages changed from {before["p95"]:.2f} to {after["p95"]:.2f} µs. '
        'Both versions update the score, caption, radio group and agent state. '
        'The new handler reuses the metadata published during change event capture. '
        'The test sets the checked radio and dispatches a synthetic change. '
        'It excludes pointer delivery, the example histogram, forced layout and paint.',
        "rating-input") + '<p><a href="../ui/rating.html">Try the rating control</a></p>'


def rating_delivery(report):
    out = '<h2 id="rating-delivery">Mouse and keyboard rating changes</h2>'
    for method, title in (("mouse", "Clicking a star"), ("keyboard", "Selecting with arrow keys")):
        a, b = [report["results"][v]["summary_us"][method] for v in ("before", "after")]
        out += _figure(
            title, f'Chromium {report["chromium"].split(".")[0]} · {report["samples"]} selections per build',
            "Combined event handler time per selection",
            [(report["baseline"], a["median"]), ("#159", b["median"])], "µs",
            f'The p95 changed from {a["p95"]:.2f} to {b["p95"]:.2f} µs. '
            'The browser delivers a click, input and change on the radio. '
            'We sum the time from document capture to bubbling for these three events. '
            'This excludes time between events, physical input latency, deferred work and paint.',
            "rating-delivery", series=method)
    out += ('<p>The 100-selection <a href="rating-delivery-pilot.json">pilot run</a> '
            'had a higher mouse p95 on the new build (1,230 vs 950 µs). '
            'Tail timings varied between runs. These results describe one browser on a shared host.</p>')
    return out + '<p><a href="../ui/rating.html">Try the rating</a> · <a href="#rating-input">Compare the synthetic change test</a></p>'


def kit_payload(report, delivery):
    before, after = (report[k] for k in ("before", "after"))
    rows = []
    for slug, label in (("rating", "Rating"), ("range-slider", "Price filter")):
        for version, data in ((report["baseline"], before), ("#160", after)):
            rows.append((f"{label} · {version}", data["groups"][slug]["zip_bytes"] / 1024))
    a, b = (data["sums"]["zip_bytes"] for data in (before, after))
    count = len(after["groups"])
    out = '<h2 id="kit-payload">What comes with a component?</h2>'
    out += _figure(
        "Offline example downloads", f'{count} groups · ZIP archives', "Archive size",
        rows, "KiB",
        f'Downloading all {count} examples separately takes {b:,} bytes instead of {a:,} '
        f'({100 * (a - b) / a:.1f}% smaller). Each ZIP includes the example, license and its own '
        'copy of shared files. This is a file size comparison. Network speed and browser caching vary.',
        "kit-payload", key="Shorter bars mean smaller downloads")
    out += ('<p>The <a href="../ui/rating.html">rating</a> and '
            '<a href="../ui/range-slider.html">price filter</a> share form reset logic. '
            'Each now imports only its own control. Other examples skip the star selection code. '
            'The full kit still supports importing both from <code>scales.js</code>.</p>')
    timings = []
    for method, name in (("mouse", "Mouse"), ("keyboard", "Keys")):
        for k, label in (("before", delivery["baseline"]), ("after", "#160")):
            t = delivery["results"][k]["summary_us"][method]
            timings.append(f'<tr><th scope="row">{name} · {label}</th><td>{t["median"]:g}</td><td>{t["p95"]:g}</td></tr>')
    return out + f'''<h3>Did the smaller rating package respond faster?</h3>
<p>Mouse median time held steady. Both p95 values increased in this run.
The p95 is the time at or below which 95% of selections finished the measured work.</p>
<div class="table-wrap"><table><thead><tr><th>Input · build</th><th>Median (µs)</th>
<th>p95 (µs)</th></tr></thead><tbody>{"".join(timings)}</tbody></table></div>
<p>Headless Chromium · {delivery["samples"]} selections per input and build.
We sum the capture-to-bubble intervals of click, input and change events.
This excludes gaps, physical input, deferred work and paint.
<a href="rating-modules.json">Selection samples (JSON)</a></p>'''


def scale_cache(report):
    rows = []
    details = []
    for slug, name in (("rating", "Rating"), ("range-slider", "Price filter")):
        data = report[slug]
        current = data["current"]
        for version, label in (("a8bb94a", "combined"), ("current", "split")):
            rows.append((f"{name} · {label}", data[version]["cold"]["bodyBytes"] / 1024))
        values = [current["cold"], current["repeat"], current["sibling"], data["39221ea"]["upgrade"]]
        cells = "".join(f'<td>{v["bodyBytes"]:,}</td>' for v in values)
        details.append(f'<tr><th scope="row">{name}</th>{cells}</tr>')
    total = sum(report["rating"]["current"][k]["bodyBytes"] for k in ("cold", "sibling"))
    return ('<h2 id="scale-cache">Which modules does the browser download?</h2>' +
            _figure("First visit with an empty cache",
                    f'Chromium {report["chromium"].split(".")[0]} · Local HTTP server',
                    "Uncompressed module bodies", rows, "KiB",
                    "The combined build (a8bb94a) requested two files. The split build (#161) "
                    "requests three smaller files. Each page loads the shared agent and reset "
                    "helpers plus one control.", "scale-cache", key="Shorter bars mean fewer bytes") +
            f'''<div class="table-wrap"><table><caption>Module bytes served per visit</caption>
<thead><tr><th>Start page</th><th>First</th><th>Repeat</th><th>Other page</th><th>Upgrade</th></tr></thead>
<tbody>{"".join(details)}</tbody></table></div>
<p>Open either example, revisit it, then switch to the other. The repeat uses the cache.
The other page needs only its own control. Together they cost {total:,} bytes.
Upgrade measures returning to the start page after moving from #160 to #161 with both
examples already cached. Only the updated control downloads.</p>
<p>Each starting page gets a fresh browser context and a one-hour JavaScript cache.
We checked versioned URLs against server requests. Zero means no new module requests.
This excludes page scripts outside <code>ui/modules/</code>, HTML, CSS and headers.
These counts measure neither loading time nor the live CDN cache policy.</p>''')


def theme_paths(report):
    old, new = (report["results"][v] for v in ("before", "after"))
    count = report["sessions"] * report["samples"] * report["restores_per_batch"]
    out = '''<h2 id="theme-paths">Where is the theme saved?</h2>
<p>A saved preference normally applies across tabs. If saving fails, the current tab
tries session storage. If both writes fail, the current page remembers the choice
until it is discarded. A later tab-local choice can replace it on Back.</p>
<p>Each test restores dark mode. The session and memory cases override an older light
preference. Write failures occur during setup, outside the timed interval.</p>'''
    for header, title in (("core", "Core documentation"), ("reference", "UI Kit reference")):
        rows, tails = [], []
        for path, label in (("local", "Saved"), ("session", "Tab"), ("memory", "Page")):
            key = header + "_" + path
            a, b = (result[key]["summary_ms_per_restore"] for result in (old, new))
            rows.extend([(label + " · #162", a["median"] * 1000),
                         (label + " · #163", b["median"] * 1000)])
            tails.append(f'<tr><th scope="row">{label}</th><td>{a["p95"]*1000:.1f}</td>'
                         f'<td>{b["p95"]*1000:.1f}</td></tr>')
        out += _figure(title, f'Chromium · {count:,} synthetic events per path and build',
                       "Time per unchanged restore", rows, "µs",
                       "The p95 table shows slower batches. Results vary between runs. "
                       "These measurements exclude actual navigation, rendering and physical input.",
                       "theme-paths", series=header)
        out += f'''<div class="table-wrap"><table><caption>{title} · p95 of batch means (µs)</caption>
<thead><tr><th>Storage</th><th>#162</th><th>#163</th></tr></thead>
<tbody>{"".join(tails)}</tbody></table></div>'''
    return out + (f'<p>The core saved path slowed in this run. All three UI Kit medians fell. '
                  f'The script grew from {old["bytes"]:,} to {new["bytes"]:,} bytes. '
                  'Both builds avoided DOM writes when the header was already correct. '
                  'The new build also repairs stale button metadata when the theme stays the same.</p>')


def saved_reports(report):
    empty, full = (report["results"][key] for key in ("empty", "twelve"))
    return '''<h2 id="saved-reports">Revisiting a saved measurement</h2>
<p>Open the bookmark button beside search and save the named selection.
Switch topics and save another. The list holds up to 12 reports in this browser.
Follow each link to compare the original charts, checking the units and workload first.
If storage is unavailable, changes last only on this page.</p>''' + _figure(
        "Opening and closing the saved list",
        f'Chromium · {report["batches"]} batches of {report["repeats"]} pairs per list',
        "Time for one open and close",
        [("Empty", empty["median_ms"]), ("12 reports", full["median_ms"])], "ms",
        f'The p95 of batch averages was {empty["p95_ms"]:.2f} ms empty and {full["p95_ms"]:.2f} ms full. '
        'These synthetic clicks include agent updates and forced layout on a warmed page. '
        'They exclude the first list build, saving, navigation, paint and physical input.',
        "saved-reports") + '<p><a href="saved-share.json">Copy-link checks before and after this change (JSON)</a></p>'


def report_combo(report):
    rows = [(f'{name} · {result["count"]} rows', result["median_ms"])
            for name, result in (("Filter", report["results"]["rating"]), ("Clear", report["results"]["empty"]))]
    return '<h2 id="report-combo">Searching measurements within a topic</h2>' + _figure(
        "UI Kit measurement menu", f'Chromium {report["chromium"].split(".")[0]} · Linux · {report["batches"]} batches',
        "Time per input", rows, "ms",
        f'Type <code>rating</code> to narrow the list or clear it to restore every option. '
        f'The combined p95 was {report["p95_ms"]:.2f} ms across batch averages. '
        'This measures synthetic input and layout in an open menu. It excludes opening, keyboard delay and paint.',
        "report-combo")


def saved_edits(previous, original):
    before, after = (previous["results"][key] for key in ("baseline", "candidate"))
    for run in (previous, original):
        if run["ids"] != previous["ids"] or len(run["ids"]) != 12:
            raise ValueError("Saved report workload changed")
        for arm in run["results"].values():
            for metric in ("first_open", "edit_cycle"):
                if len(arm[metric]["samples_ms"]) != run["samples"]:
                    raise ValueError("Incomplete Saved timing samples")
    def changes(result):
        cycle = result["edit_cycle"]
        return cycle["added"] + cycle["removed"]

    def plot(key, label, detail):
        return _figure(label, f'Chromium {previous["chromium"].split(".")[0]} · Linux · {previous["samples"]} paired samples',
                       "Time per operation", [("11ff2b0", before[key]["median_ms"]),
                                              ("Retain rows", after[key]["median_ms"])], "ms",
                       f'{detail} The p95 was {before[key]["p95_ms"]:.2f} ms before and '
                       f'{after[key]["p95_ms"]:.2f} ms after.', "saved-edits", series=key)

    return (f'''<h2 id="saved-edits">Editing a full list of saved reports</h2>
<p>Keep a saved link focused while another tab edits the list. Its position can change.
If that report disappears, focus moves to the same kind of control in the nearest remaining row.</p>
<p>Removing the last report and saving it again previously caused {changes(before)} row insertions
and removals. Reusing the other eleven rows reduces that total to {changes(after)}.
The first opening still creates all twelve rows.</p>'''
            + plot("first_open", "First opening", "One click in a fresh document after loading.")
            + plot("edit_cycle", "Remove and save again",
                   f'Each sample averages {previous["cycles"]} cycles using the selection button.')
            + '''<p>These synthetic clicks include layout and agent updates. They exclude page loading,
paint, physical input and cross-tab delivery. The plots compare against the preceding release.
A <a href="saved-edits-164.json">separate comparison with the original Saved panel</a>
also includes intervening documentation changes.</p>''')


def saved_open(report, baseline_profile, candidate_profile, scan, repeat):
    """Validate the comparison and link the instrumented traces separately."""
    from math import ceil, isfinite
    from statistics import median

    count = report["samples"]
    if count < 20 or len(report["ids"]) != 12:
        raise ValueError("Expected at least 20 paired first openings and a full list")
    arms = report["results"]
    for name, profile in (("baseline", baseline_profile), ("candidate", candidate_profile)):
        if (arms[name]["finder_sha256"] != profile["finder_sha256"] or profile["ids"] != report["ids"]
                or arms[name]["css_sha256"] != profile["css_sha256"]
                or repeat["results"][name]["html_sha256"] != arms[name]["html_sha256"]):
            raise ValueError("Profile and first-open workload differ")
        for size in ("empty", "twelve"):
            result = arms[name][size]
            values = result["samples_ms"]
            if (len(values) != count or not all(isfinite(t) and t > 0 for t in values)
                    or round(median(values), 6) != result["median_ms"]
                    or sorted(values)[ceil(.95 * count) - 1] != result["p95_ms"]):
                raise ValueError("Invalid first-open timing summary")

    def chart(size, title):
        old, new = (arms[name][size] for name in ("baseline", "candidate"))
        faster = sum(b < a for a, b in zip(old["samples_ms"], new["samples_ms"]))
        return _figure(title, f'Linux Chromium {report["chromium"].split(".")[0]} · {count} pairs',
                       "Time to first layout", [("aa8af67", old["median_ms"]), ("Updated", new["median_ms"])],
                       "ms", f'The p95 went from {old["p95_ms"]:.2f} to {new["p95_ms"]:.2f} ms. '
                       f'The new panel opened faster in {faster} of {count} pairs.', "saved-open", series=size)

    def tails(data, metric):
        a, b = (data["results"][name][metric]["p95_ms"] for name in ("baseline", "candidate"))
        return f"{a:.2f} to {b:.2f} ms"

    return ('''<h2 id="saved-open">Opening Saved for the first time</h2>
<p>Open the bookmark menu after a fresh page load. The panel builds its rows on demand.
It publishes agent actions and state in one pass, reserves scrollbar space and resets
scroll position only on subsequent openings.</p>'''
            + chart("empty", "Empty list") + chart("twelve", "Twelve saved reports")
            + f'''<p>The slower openings varied between runs. With twelve rows, the p95 went from
{tails(report, "twelve")} here and from {tails(repeat, "first_open")} in a
<a href="saved-open-edits.json">second run that also timed edits</a>.
These samples do not establish a consistent improvement in the slowest openings.</p>
<p>The <a href="saved-open-scan.json">earlier JavaScript-only trial</a> recorded a full-list p95
change from {tails(scan, "twelve")}. Each comparison used its own baseline. The builds took turns
going first. Timings include synthetic clicks and layout, including work after the handler returns.
They exclude loading, paint and physical input.</p>
<p>Compare instrumented traces for the <a href="saved-profile-before.json">original</a>,
<a href="saved-profile-scan.json">single scan</a> and
<a href="saved-profile-after.json">updated layout</a>. Their phase medians do not add up to a total.</p>''')


def renderer_repeat(report):
    hashes = ["06fd3ea8114bd8877dc5cf819caea36def3096d7440db90ac6b0ff0aeabd0fa2",
              "b5415b043a361810a5189530e1ced9d48afc5eb617229705efeeddeb3c24d6a0"]
    metrics = block_summary(report, "simd128", hashes, "156.0.8078.79", n_visits=10, blocks=16)
    a, b, _ = metrics["active"]
    idle_a, idle_b, _ = metrics["idle"]
    return _figure(
        "Dashboard redraw across revisions", "Linux Chromium 156 · SIMD128 · 760 × 320",
        "Median CPU time per redraw", [("8de8ef5", a / 1000), ("203fef4", b / 1000)], "µs",
        "Both builds use SIMD128. Each of ten browser visits alternated the two revisions "
        "over 16 blocks of 96 redraws after four warmups. Bars show the median of visit medians. "
        f"Idle steps took {idle_a:.2f} and {idle_b:.2f} ns respectively. "
        "This repeat excluded concurrent guide tests and does not measure display latency.",
        "dashboard-opt15-repeat")


def win32_tabs(history, pilot, paired):
    from bench_win32_pairs import LABELS, SIZES, summarize, validate

    for trial in (history, pilot, paired):
        runs = trial["runs"]
        if trial["pairs"] != len(runs) or len(runs) != 8 or trial["cpu"] != 2:
            raise ValueError("Expected eight Win32 pairs on CPU 2")
        for i, run in enumerate(runs):
            if tuple(run["order"]) != (LABELS if i % 2 == 0 else LABELS[::-1]):
                raise ValueError("Win32 process order did not alternate")
            for label in LABELS:
                validate(run[label])
        for i, (w, h) in enumerate(SIZES):
            if trial["summary"][f"{w}x{h}"] != summarize(runs, i):
                raise ValueError("Stale Win32 summary")
    if not (history["binary_sha256"]["candidate"] == pilot["binary_sha256"]["baseline"]
            == paired["binary_sha256"]["baseline"]):
        raise ValueError("Expected a shared Win32 baseline")

    parts = ['''<h2 id="win32-tabs">Moving focus in a Win32 window</h2>
<p>Pressing Tab changes the focus outline and caret. The previous build sent every row
to GDI. The new build compares the top and bottom rows with the last image and sends
the band between the first and last changes. It also restores exposed pixels from the
cache while the application is idle.</p>
<p>Wine 10 on Linux with Xvfb, MinGW GCC 14, release build without GSAP.
Each of eight pairs alternated which executable ran first. Each process made 12 warmup
and 102 measured transitions per size on CPU 2. The clock starts before posting Tab
and stops when the frame step returns. The test checks focus after every press.
It excludes monitor refresh and physical keyboard latency.</p>''']
    for width, height in SIZES:
        key = f"{width}x{height}"
        row = paired["summary"][key]
        before, after = [row[label] for label in LABELS]
        reduction = 100 * (1 - after["median_ns"] / before["median_ns"])
        wins = row["paired_median_wins"]["candidate"]
        parts.append(_figure(
            f"{width} × {height} window", f'{before["count"]} transitions per build · {wins} of 8 pairs faster',
            "Tab to GDI submission",
            [("Full frame", before["median_ns"] / 1e6), ("Changed rows", after["median_ns"] / 1e6)],
            "ms", f'Median time fell {reduction:.1f}%. The p95 went from {before["p95_ns"]/1e6:.2f} ms '
            f'to {after["p95_ns"]/1e6:.2f} ms.', "win32-paired", series=width))
    parts.append('''<p>We also repeated the earlier comparison between a9162ca and a70af99.
The previous slowdown did not recur in that paired run. The charts compare a70af99
with the changed-row build in a separate run. Shared CPU load can affect both series.
The six <a href="../platforms/windows/#account">account images</a> matched before and after.
Native Windows and dense animation workloads need separate measurements.</p>
<p><a href="win32-history.json">Historical repeat</a> ·
<a href="win32-pilot.json">Initial trial before the repaint fixes</a></p>''')
    return "".join(parts)


def saved_thread(history, wall, trace, edits):
    """Keep traced renderer intervals distinct from ordinary first clicks."""
    from math import ceil, isfinite
    from statistics import median

    def validate(row, values, count):
        if (len(values) != count or not all(isfinite(v) and v > 0 for v in values)
                or round(row["median_ms"], 6) != round(median(values), 6)
                or row["p95_ms"] != sorted(values)[ceil(count * .95) - 1]):
            raise ValueError("Invalid Saved timing distribution")

    for name in ("baseline", "candidate"):
        arm = wall["results"][name]
        traced = trace["results"][name]
        edit = edits["results"][name]
        if (any(arm[k] != traced[k] for k in ("finder_sha256", "css_sha256", "html_sha256"))
                or arm["html_sha256"] != edit["html_sha256"]):
            raise ValueError("Saved traces and edit trials used different builds")
        for fixture in ("empty", "twelve"):
            for trial in (history, wall, trace):
                result = trial["results"][name][fixture]
                validate(result, result["samples_ms"], trial["samples"])
            row = traced[fixture]
            for clock in ("thread", "wall"):
                validate(row[clock], row[clock + "_ms"], trace["samples"])
        for key in ("first_open", "edit_cycle"):
            validate(edit[key], edit[key]["samples_ms"], edits["samples"])

    def tails(data, key):
        a, b = (data["results"][name][key]["p95_ms"] for name in ("baseline", "candidate"))
        return f"{a:.2f} to {b:.2f} ms"

    before, after = (edits["results"][name]["edit_cycle"] for name in ("baseline", "candidate"))
    inversions = sum(cpu > elapsed for arm in trace["results"].values()
                     for key in ("empty", "twelve")
                     for cpu, elapsed in zip(arm[key]["thread_ms"], arm[key]["wall_ms"]))
    parts = [f"""<h3>How much of the wait uses the CPU?</h3>
<p>After fixing detached Saved controls and the copy confirmation, we repeated the
first-click test against 9968aef. The panel still builds its rows on demand.
In <a href="saved-wall.json">{wall["samples"]} alternating pairs</a> the p95 changed
from {tails(wall, "empty")} with no rows and from {tails(wall, "twelve")} with twelve.
A <a href="saved-guard-edits.json">separate edit test</a> recorded
{tails(edits, "first_open")} on opening a full list. Removing and restoring a report
took a median {before["median_ms"]:.2f} ms before and {after["median_ms"]:.2f} ms after.
That edit cost increased. These runs do not show a consistent speedup.</p>"""]
    for name, title in (("baseline", "Previous toolbar"), ("candidate", "Updated toolbar")):
        row = trace["results"][name]["twelve"]
        parts.append(_figure(title, f'{trace["samples"]} traced openings · twelve reports',
                             "Median click through layout",
                             [("Thread CPU", row["thread"]["median_ms"]), ("Elapsed", row["wall"]["median_ms"])],
                             "ms", f'At p95, renderer CPU took {row["thread"]["p95_ms"]:.2f} ms '
                             f'and elapsed time was {row["wall"]["p95_ms"]:.2f} ms.', "saved-thread", series=name))
    parts.append(f"""<p>Chromium trace marks bracket the same click and layout. Thread CPU
counts execution on the renderer thread. Elapsed time also includes waiting. The probes
add work. In {inversions} of {4 * trace["samples"]} intervals the thread clock even exceeded
the elapsed clock. Treat these as separate clock readings and avoid subtracting them
to estimate waiting. Paint is excluded.</p>
<p>A <a href="saved-long.json">longer historical repeat</a> of the earlier releases
({history["samples"]} pairs) measured a twelve-row p95 change from {tails(history, "twelve")}.
Other tests shared the host during that repeat. These runs cannot establish a stable
worst-case latency on a dedicated device.</p>""")
    return "".join(parts)


def viewer_pairs(report, pilot, experiment):
    from viewer_report import factors, summary

    results = summary(report)
    earlier = summary(pilot, pilot=True)
    tails = factors(experiment)
    html = """<h2 id="viewer-pairs">Opening a platform preview</h2>
<p>Does keeping the controls visible during rotation change the time to open a preview?
We measured the Button image on the Linux guide in desktop Chromium at 1280 × 800.
Each pair compares the original viewer (A, be21c92) with the rotation update (B, c742e63).
The thumbnail was already decoded. Timing starts at a synthetic click and ends when the
enlarged image decodes, including a forced layout. It excludes display latency.</p>"""
    for theme in ("light", "dark"):
        data = results[theme]["open_decode_ms"]
        rows = [(label + " · " + arm, data[key][arm])
                for key, label in (("first", "First"), ("median", "Repeat")) for arm in "AB"]
        tail = data["pooled_p95"]
        html += _figure(
            theme.title() + " theme", "12 pairs · 10 repeats per session",
            "Time to decode", rows, "ms",
            f'B was faster in {data["first"]["faster"]} of 12 pairs on first open and '
            f'{data["median"]["faster"]} of 12 on repeat medians. Across 120 repeats per build, '
            f'p95 was {tail["A"]:.2f} ms for A and {tail["B"]:.2f} ms for B.',
            "viewer-pairs", series=theme)
    dark = earlier["dark"]["open_decode_ms"]["pooled_p95"]
    return html + f"""<p>We switched the order each round and used a fresh browser context per build.
First bars show the median across sessions. Repeat bars show the median of session medians.
The 120 repeats share 12 sessions. Browser scheduling can affect both decode and close events.
The <a href="viewer-pilot.json">pilot</a> measured dark repeat p95 at {dark["A"]:.2f} ms
for A and {dark["B"]:.2f} ms for B. The follow-up also verified cleanup after closing and
watched for delayed image requests. Both files separate synchronous close work from
elapsed time through the queued close event.</p>
<p>We also tested four temporary variants of B in dark mode. Repeat p95 across 80
opens per variant was {tails["GF"]:.2f} ms with both changes, {tails["G"]:.2f} ms
with the grid alone, {tails["F"]:.2f} ms with the focus call alone and
{tails["none"]:.2f} ms with neither. The launcher already had keyboard focus.
This small desktop experiment cannot establish the cause of slow opens or measure
phone rotation. <a href="viewer-factors.json">Four variant samples</a></p>"""


def catalog_startup(report):
    from native_catalog_check import HOSTS

    if report["viewport"] != [568, 320]:
        raise ValueError("Unexpected gallery viewport")
    rows = []
    for version, label in (("baseline", "Before"), ("candidate", "After")):
        guides = report[version]["guides"]
        if guides.keys() != HOSTS:
            raise ValueError("Missing platform touch trace")
        for mode in ("direct", "delayed"):
            hits = 0
            for host, runs in guides.items():
                trial = runs[mode]
                events = trial["events"]
                target = f"native-{host}-zoom-button"
                if [(e["type"], e["pointer"]) for e in events] != [("pointerdown", "touch"), ("click", "touch")]:
                    raise ValueError("Missing touch event")
                if trial["viewer"] != (events[-1]["target"] == target):
                    raise ValueError("Inconsistent touch result")
                if version == "candidate":
                    if events[0]["target"] != target or not trial["viewer"]:
                        raise ValueError("Lost gallery touch")
                    if mode == "delayed" and trial["before"] != trial["after"]:
                        raise ValueError("Moved gallery target")
                hits += trial["viewer"]
            rows.append((f"{label} · {mode}", hits))

    down, click = report["baseline"]["guides"]["linux"]["direct"]["events"]
    distance = click["scrollY"] - down["scrollY"]
    if (down["target"], click["target"]) != ("native-linux-zoom-button", "native-linux-button") or (
            down["clientY"] != click["clientY"] or down["buttonY"] - click["buttonY"] != distance):
        raise ValueError("Expected the historical Linux scroll trace")
    return '<h2 id="catalog-startup">Can the first tap open the preview?</h2>' + _figure(
        "Opening the Button preview", "Chromium · 568 × 320 · default motion",
        "Successful opens across five guides", rows, "opens",
        f"The earlier Linux guide scrolled {distance} CSS pixels between pointer down and click. "
        "The tap started on the expand button and landed on the reference link. Direct visits "
        "tap as soon as the page loads. Delayed visits hold back the docs module, center the "
        "button and tap its original screen position after the module arrives. Each bar covers "
        "one synthetic touch per guide. These checks do not estimate user failure rates.",
        "catalog-startup", digits=0, key="Successful opens out of five · higher is better")


def viewer_wait(report):
    from viewer_report import wait_summary

    stats = wait_summary(report)
    html = """<h2 id="viewer-wait">What happens after layout?</h2>
<p>Both trials open the same Button preview on the Linux guide. After forcing layout,
we time the browser’s decode promise on either the enlarged image or its already
decoded thumbnail. The thumbnail is a control. Even a cached image can wait for
browser scheduling. These intervals exclude layout and do not measure CPU work,
painting or display latency.</p>
<p>We compared the original viewer (A, be21c92) and the rotation update (B, c742e63)
in Chromium at 1280 × 800. Each of four browser sessions used a fresh context for each
build and theme. After one warm-up pair, each context alternated ten opens per target.
Bars show the median of four session medians.</p>"""
    for theme in ("light", "dark"):
        rows = [(f"{arm} · {label}", stats[False, theme, arm, kind]["median"])
                for arm in "AB" for kind, label in (("viewer", "Viewer"), ("thumbnail", "Control"))]
        a, b = [stats[False, theme, arm, "viewer"] for arm in "AB"]
        html += _figure(
            theme.title() + " theme", "40 waits per bar · four sessions", "Post-layout wait",
            rows, "ms",
            f'Viewer p95 was {a["p95"]:.2f} ms for A and {b["p95"]:.2f} ms for B. '
            f'Waits of at least 16 ms occurred {sum(a["slow_waits"])} times for A '
            f'and {sum(b["slow_waits"])} times for B.', "viewer-wait", series=theme)
    probe = stats[True, "dark", "B", "viewer"]
    return html + f"""<p>In four separate diagnostic sessions we posted a message at layout
and timed its callback alongside decode. On B in dark mode, {sum(probe["slow_waits"])}
viewer waits reached 16 ms. In {probe["overlap"]} of those opens the message also
took at least 16 ms. This threshold describes elapsed time. It cannot identify a
missed frame or assign a cause. Diagnostic samples are excluded from the bars.</p>"""


def opt18(report):
    """Display pooled block costs separately from paired visit comparisons."""
    from dashboard_report import opt18_summary

    stats = opt18_summary(report)
    groups, rows = [], []
    operations = (("active", "Redraw", "µs"), ("lifecycle", "Mount and close", "µs"), ("idle", "Idle", "ns"))
    for op, label, unit in operations:
        maximum = max(max(stats[t][op]["p50"]) for t in ("scalar", "simd128"))
        scale = 1000 if unit == "µs" else 1
        for target, name in (("scalar", "Scalar"), ("simd128", "SIMD128")):
            data = stats[target][op]
            bars = "".join(
                f'<div class="plot-row"><span>{rev}</span><svg aria-hidden="true" width="100%" height="10">'
                f'<rect width="{100 * ns / maximum:.3f}%" height="10" rx="3"/></svg>'
                f'<span>{ns / scale:,.1f} {unit}</span></div>'
                for rev, ns in zip(("01bacfe", "7688a6e"), data["p50"]))
            tail = " → ".join(f"{ns / scale:,.1f}" for ns in data["p95"])
            groups.append(f'<div class="plot-group"><div class="plot-name">{name} · {label}</div>'
                          f'<small>P95 · {tail} {unit}</small>{bars}</div>')

    def order_row(title, data):
        return (f'<tr><th scope="row">{title}</th><td>{data["ratio"]:.3f}</td>'
                f'<td>{data["wins"]}/10</td><td>{data["block_wins"]}/160</td><td>{data["block_ties"]}</td>'
                + "".join(f"<td>{x:.3f}</td>" for x in (*data["order"], *data["block_order"])) + "</tr>")

    for key, name in (("scalar", "Scalar"), ("simd128", "SIMD128")):
        for op, label, _ in operations:
            rows.append(order_row(name + " · " + label, stats[key][op]))
    for key, name in (("control_a", "A vs A"), ("control_b", "B vs B")):
        rows.append(order_row(name + " · SIMD128 redraw", stats[key]["active"]))
    scalar, simd = (stats[t]["active"] for t in ("scalar", "simd128"))
    return f"""<h2 id="opt18-isolated">Did OPT-18 speed up the WASM dashboard?</h2>
<figure class="wasm-plot matrix-replay" data-gpui-scope="opt18" data-gpui-component="benchmark">
<figcaption><strong>Dashboard costs across two releases</strong>
<span>Linux · Chromium 156 · 760 × 320 · GSAP-C · 10 visits per comparison</span></figcaption>
<p>Build B (7688a6e) took less time to redraw than A (01bacfe) in {scalar["wins"]} of 10 scalar visits
and {simd["wins"]} of 10 SIMD128 visits. The SIMD128 result changed direction with execution order.
With identical copies of each SIMD128 build, the second label took
{abs(stats["control_a"]["active"]["ratio"] - 1):.1%} less time for A and
{stats["control_b"]["active"]["ratio"] - 1:.1%} more for B. The smaller difference between releases
could be measurement noise.</p>
<div class="plot-key">Bars show median time per operation. Shorter is faster. Each pair of charts shares a scale.
P95 shows the slower end of the 160 block averages for A → B.</div>
<div class="trace-grid seek-grid">{"".join(groups)}</div>
<details><summary data-gpui-id="opt18-order">Paired ratios, execution order and identical builds</summary>
<p>Divide B time by A time in each block. Take the median within each visit and then across visits.
Below 1 means B took less time. The first two order columns group visits by which module loaded first.
The last two group blocks within each visit by which module ran first. The last two rows repeat the
test with identical modules to show how much results can vary without a code change.</p>
<div class="scroll-table" tabindex="0" role="region" data-gpui-id="opt18-table" data-gpui-action="scroll" aria-label="Dashboard execution order">
<table class="data-tbl"><thead><tr><th>Workload</th><th>B/A</th><th>B faster · visits</th>
<th>B faster · blocks</th><th>Tied blocks</th><th>Load A first</th><th>Load B first</th>
<th>Run A first</th><th>Run B first</th></tr></thead><tbody>{"".join(rows)}</tbody></table></div>
<p>Each fresh Chromium process loaded both modules, alternating load order across visits.
After four warmups, 16 blocks alternated execution order. Each measured 96 redraws with an action every
eight frames, eight create / first frame / destroy cycles and 32,768 idle calls. Block averages share a process.
P95 is the 152nd sorted average. Individual frame latency and screen presentation are outside the test.</p>
<p>The harness checked the reference trace, end-of-block framebuffer hashes, frame allocations
and wake-up behavior. No other browser test ran alongside these trials. The host was shared.</p></details>
<p><a href="opt18-isolated.json" data-gpui-id="opt18-samples">Raw samples and module hashes (JSON)</a></p>
</figure>"""


def catalog_restore(report):
    from math import isfinite
    from statistics import median

    expected = [(order, w) for order in ("AB", "AA", "BA", "BB", "BA", "AB") for w in (320, 1360)]
    if (report["css"] != {"A": "911404fabe525b7c4e0df095e926b632ec3d2614b7d4a473ff029be1358d244c",
                         "B": "ae70ef44348fadffc65e716e6ab1a86eaf89e42ede5e10d8246f273421bd230e"}
            or report["rows"] != ["native", "all"]
            or report["columns"] != ["click_ms", "style_read_ms", "layout_read_ms", "total_ms",
                                      "next_raf_ms", "height_px", "scroll_y"]
            or [(run["order"], run["width"]) for run in report["runs"]] != expected):
        raise ValueError("Unexpected filter trial")
    samples = {(w, arm): [] for w in (320, 1360) for arm in "AB"}
    for run in report["runs"]:
        for arm, visit in zip(run["order"], run["visits"], strict=True):
            if len(visit["rows"]) != 16:
                raise ValueError("Incomplete filter trial")
            for pair in visit["rows"]:
                if len(pair) != 2 or any(
                    len(row) != 7 or any(type(v) not in (float, int) or not isfinite(v) or v < 0 for v in row)
                    or row[3] <= 0 or abs(sum(row[:3]) - row[3]) > 0.001 or row[5] <= 0 for row in pair
                ):
                    raise ValueError("Invalid filter sample")
            if run["order"] in ("AB", "BA"):
                samples[run["width"], arm].append(median(pair[1][3] for pair in visit["rows"][1:]))
    bars = [(f'{w} px · {label}', median(samples[w, arm]))
            for w in (320, 1360) for arm, label in (("A", "Original"), ("B", "Reuse"))]
    return '<h2 id="catalog-restore">How quickly do the previews return?</h2>' + _figure(
        "Restoring 20 preview cards", "Linux guide · Chromium 156",
        "Native only → All", bars, "ms",
        "The original stylesheet removes hidden groups from layout. The revised version keeps their "
        "layout trees and skips their contents. Each bar summarizes four visits with 15 warm switches "
        "per visit. We measured a synthetic click through style and layout reads with decoded thumbnails. "
        "The first switch, identical-build controls and next animation frame waits appear separately in "
        "the raw data. Screen presentation and initial page load are outside this measurement.",
        "catalog-restore")


def guide_startup(report):
    """Validate the historical comparison before counting affected navigations."""
    from math import isfinite

    expected = [(host, width, theme, cached)
                for host, width in (("linux", 320), ("linux", 1360), ("ios", 390), ("android", 320),
                                    ("macos", 1360), ("windows", 390))
                for theme in ("light", "dark") for cached in (False, True)]
    bars = []
    final = []
    for key, label, digest in (
        ("baseline", "Original", "ae70ef44348fadffc65e716e6ab1a86eaf89e42ede5e10d8246f273421bd230e"),
        ("candidate", "Reserved", "71f93eafd2e6b597f2e2cf140c86d9b40b2d055ebcf03036439e4a73bf9a5917"),
    ):
        samples = report[key]["samples"]
        if (report[key]["hashes"]["platforms/catalog.css"] != digest
                or [(s["host"], s["width"], s["theme"], s["cached"]) for s in samples] != expected):
            raise ValueError("Unexpected platform startup comparison")
        for i, sample in enumerate(samples):
            stages = sample["stages"]
            if (len(stages) != (1 if sample["cached"] else 3)
                    or any(len(stage["boxes"]) != 5 for stage in stages)
                    or not isfinite(sample["cls"]) or sample["cls"] < 0
                    or bool(sample["cls"]) != any(e[1] > 0 and not e[2] for e in sample["events"])):
                raise ValueError("Invalid guide startup sample")
            if key == "baseline":
                final.append(stages[-1]["boxes"])
            elif (any(stage["boxes"] != final[i] for stage in stages)
                  or abs(stages[-1]["target"] - 18) > 1):
                raise ValueError("Preview geometry or anchor moved")
        for cached, mode in ((False, "Cold"), (True, "Warm")):
            bars.append((f"{label} · {mode}", sum(s["cls"] > 0 for s in samples if s["cached"] == cached)))
    return '<h2 id="guide-startup">Does the catalog move while loading?</h2>' + _figure(
        "Keeping the first card in place", "Chromium 156 · Five platform guides",
        "Visits with a positive layout shift score", bars, "of 12",
        "The revised guides reserve space for the header, previews and account images before scripts run. "
        "Cold visits stagger the stylesheet, hero image and scripts. Warm visits reuse the browser cache. "
        "We observed each visit through two animation frames after load and filter readiness. "
        "Each group covers six guide and width combinations in both themes. These are controlled "
        "browser visits, not device measurements or field rates.",
        "guide-startup", digits=0, key="Fewer affected visits are better")


def saved_identity(data):
    """Check the matched JS-only pair, identical-build control and archive."""
    from math import ceil, isfinite
    from statistics import median

    base = "68652b299e1840ce0c6181c1af0a28a8211c2fc0847694f78439e1741c2ea2e3"
    patch = "d091bb6f798575bcc5926a9b20890a75a5e49f41e799e7f7e14a696f66a857af"
    archive = "1929e8485cb0123e29a664f9a0e4efd497954e2833351d5cc9bb06e43b2d9a0d"
    scripts = {base: "0ee9784a0f2a8e7494a7e0ae4cb0600aa7ebd1c4feabfa45e2d93a0ab1bb3f7a",
               patch: "cf5901d7fca65c4fb30c12e2a8235827a9def271b001051b172b177b637a35d4"}
    css = "daa92fc64f453f74326062cc793d4720b3235025ea630021e3e5ad6080800d82"
    ids = data["open"]["ids"]
    if len(set(ids)) != 12 or any(run["ids"] != ids or run["chromium"] != "156.0.8078.79"
                                 for run in data.values()):
        raise ValueError("Different browser or Saved selection")

    def check_stats(row, samples):
        if (any(type(t) not in (int, float) or not isfinite(t) or t <= 0 for t in samples)
                or round(row["median_ms"], 6) != round(median(samples), 6)
                or row["p95_ms"] != sorted(samples)[ceil(.95 * len(samples)) - 1]):
            raise ValueError("Incorrect Saved timing summary")

    for name, n, pair in (("open", 40, (base, patch)), ("same", 20, (base, base)),
                          ("edit", 30, (base, patch)), ("earlier", 30, (archive, patch))):
        run = data[name]
        edits = name in ("edit", "earlier")
        if (run["samples"] != n or run["warmups"] != 4 or run["current"] != ids[-1]
                or run["viewport"] != {"width": 1360, "height": 900}
                or (edits and run["cycles"] != 10)):
            raise ValueError("Unexpected Saved workload")
        for arm, digest in zip(("baseline", "candidate"), pair):
            result = run["results"][arm]
            if result["html_sha256"] != digest or (not edits and (
                    result["finder_sha256"] != scripts[digest] or result["css_sha256"] != css)):
                raise ValueError("Unexpected Saved assets")
            for metric in (("first_open", "edit_cycle") if edits else ("empty", "twelve")):
                row = result[metric]
                samples = row["samples_ms"]
                if len(samples) != n:
                    raise ValueError("Incomplete Saved pair")
                check_stats(row, samples)
                if not edits:
                    check_stats(row["baseline_first"], samples[::2])
                    check_stats(row["candidate_first"], samples[1::2])

    for name, digest in (("before", base), ("after", patch)):
        profile = data[name]
        if (profile["finder_sha256"] != scripts[digest] or profile["css_sha256"] != css
                or len(profile["samples_ms"]) != 12):
            raise ValueError("Unexpected Saved profile")
        for key, value in profile["median_ms"].items():
            values = [row[key] for row in profile["samples_ms"]]
            if any(not isfinite(t) or t < 0 for t in values) or round(median(values), 3) != value:
                raise ValueError("Incorrect Saved phase median")

    def pair(name, metric, stat):
        return [data[name]["results"][arm][metric][stat] for arm in ("baseline", "candidate")]

    def change(name, metric, stat="p95_ms"):
        a, b = pair(name, metric, stat)
        return f"{a:.2f} to {b:.2f} ms"

    html = """<h3>What changed when we checked Saved actions?</h3>
<p>Buttons and links now check their identity and action before use. Unchanged selection
labels keep their text nodes across edits. We changed only the finder script and its
version and integrity references. Chromium 156 timed the first click in each fresh
document through layout, excluding page load, paint and physical input.</p>"""
    for size, title in (("empty", "Empty panel"), ("twelve", "Twelve reports")):
        rows = [(label, v) for stat, metric in (("median_ms", "Median"), ("p95_ms", "p95"))
                for label, v in zip((metric + " · before", metric + " · after"), pair("open", size, stat))]
        html += _figure(title, "40 pairs · alternating order", "Click through layout", rows, "ms",
                        f"In 20 control pairs using the same original script on both sides, "
                        f"p95 went from {change('same', size)}. Small changes can reflect run variation.",
                        "saved-identity", series=size, key="Shorter is faster · p95 is the 95th percentile")
    return html + f"""<p>A separate 30-pair trial recorded a full-panel p95 of
{change("edit", "first_open")}. Median time to remove and restore the current report
changed from {change("edit", "edit_cycle", "median_ms")}. Each sample averaged ten cycles.
The download includes the archived site comparison and separate phase profiles.
The archived page also had different content.</p>"""
