"""Paired dashboard measurements. Treat each pair of Chromium visits as one observation."""
import json
from math import isfinite
from pathlib import Path
from statistics import median

KEYS = ("stock", "compact")
METRICS = ("create", "first_render", "active", "idle", "lifecycle")


def paired(data, target, metric):
    rows = data["visits"]
    if len(rows) != 10 or (data["warmup"], data["samples"], data["active_frames"],
                           data["idle_steps"]) != (4, 12, 8, 32768):
        raise ValueError("Incomplete or incompatible trials")
    delta = []
    for i, row in enumerate(rows):
        if tuple(row["order"]) != (KEYS[::-1] if i % 2 else KEYS):
            raise ValueError("Unbalanced visit order")
        times = []
        for key in KEYS:
            samples = row["results"][target][key]["ns"][metric]
            if len(samples) != 12 or any(not isfinite(v) or v <= 0 for v in samples):
                raise ValueError("Invalid timing sample")
            times.append(median(samples))
        delta.append(round(times[1] - times[0], 3))
    return delta


def compare(control, change, snapshot):
    if len(snapshot) != 48 or any(d["snapshot"] != snapshot for d in (control, change)):
        raise ValueError("Rendering or agent trace changed")
    if control["browser"] != change["browser"]:
        raise ValueError("Browser changed")
    for target in ("scalar", "simd128"):
        ref = change["modules"][target]["compact"]
        if (any(control["modules"][target][key] != ref for key in KEYS)
                or change["modules"][target]["stock"]["sha256"] == ref["sha256"]
                or any(change["modules"][target][key]["max_bytes"] != 256 * 1048576 for key in KEYS)):
            raise ValueError("Expected same-binary control followed by a matched comparison")
        for metric in METRICS:
            yield target, metric, paired(control, target, metric), paired(change, target, metric)


def load_trials(root):
    base = Path(root) / "reports/benchmarks"
    return [json.loads((base / f"dashboard-{f}.json").read_text()) for f in ("control", "change")] + [
        json.loads((base / "gsap-cache.json").read_text())["snapshot"]]


def blocks(data, expected):
    if (data["modules"] != expected or len(data["visits"]) != 10 or
            (data["blocks"], data["redraws"], data["lifecycles"], data["warmup"]) != (16, 96, 8, 4)):
        raise ValueError("Incompatible block trial")
    result = {"active": [], "lifecycle": []}
    for i, visit in enumerate(data["visits"]):
        if len(visit["rows"]) != 16 or visit["order"] != list("ba" if i % 2 else "ab"):
            raise ValueError("Trial order changed")
        for row in visit["rows"]:
            if row["a"]["hash"] != row["b"]["hash"]:
                raise ValueError("Dashboard output diverged")
        for metric in result:
            if any(not isfinite(row[key][metric]) or row[key][metric] <= 0
                   for row in visit["rows"] for key in ("a", "b")):
                raise ValueError("Invalid block cost")
            result[metric].append(median(r["b"][metric] - r["a"][metric] for r in visit["rows"]))
    return result


def dashboard_report(root):
    def read(name):
        return json.loads((Path(root) / "reports/benchmarks" / f"dashboard-{name}.json").read_text())
    control, change, snapshot = load_trials(root)
    modules = change["modules"]["simd128"]
    old, current = [modules[key]["sha256"] for key in KEYS]
    same = blocks(read("same"), {"a": current, "b": current})
    paired_blocks = blocks(read("paired"), {"a": old, "b": current})
    profile, heap = read("profile"), read("heap")
    frame = heap["single"][2]
    if (profile["sha256"] != current or frame["phase"] != "active_8" or
            any(frame[key] for key in ("alloc_calls", "free_calls", "alloc_visits", "free_visits"))):
        raise ValueError("Review allocator activity before publishing")
    result = ['''<h2 id="dashboard-control">Did heap reuse slow down the dashboard?</h2>
<p>The earlier SIMD128 slowdown did not repeat consistently. We measured identical
binaries first, then compared the allocator in 8cab264 with efb580d. A separate
instrumented run counted no allocation, release or free-list lookup during eight
active frames. The timing trials use unmodified modules.</p>
<details><summary>Paired deltas and execution order</summary>
<p>Median paired change in µs, second label minus first. Negative means faster.
The control compares two copies of efb580d. Ten pairs of fresh Chromium
processes alternate launch order. Each visit includes four warmups and twelve samples.
Active redraw averages eight frames. Lifecycle includes creation, a dashboard
step and teardown. The two order columns each contain five pairs.</p>
<div class="scroll-table" tabindex="0" role="region" aria-label="Paired changes">
<table class="data-tbl"><thead><tr><th>Variant</th><th>Operation</th><th>Control</th>
<th>Change</th><th>Old first</th><th>New first</th></tr></thead><tbody>''']
    for target, metric, baseline, trial in compare(control, change, snapshot):
        if metric == "idle":
            continue
        cells = "".join(f"<td>{median(v)/1000:+.2f}</td>" for v in (baseline, trial, trial[::2], trial[1::2]))
        result.append(f"<tr><th>{target}</th><td>{metric.replace('_',' ')}</td>{cells}</tr>")
    result.append('''</tbody></table></div>
<p>In the second experiment both SIMD128 modules share a page. Each of ten visits
alternates sixteen measured blocks after four warmups. Each block runs 96 frames
and eight additional lifecycles with one dashboard kept alive. Median paired
block differences per visit, then median across visits.</p><ul>''')
    for k in same:
        result.append(f"<li>{k.capitalize()} · control {median(same[k])/1000:+.2f} µs · change {median(paired_blocks[k])/1000:+.2f} µs</li>")
    result.append("</ul></details>" + links("dashboard", ("control","change","same","paired","profile","heap")))
    return "".join(result)


def links(prefix, labels):
    return "<p>Raw JSON · " + " · ".join(f'<a href="{prefix}-{label}.json">{label}</a>' for label in labels) + "</p>"


def uniform_report(root):
    labels = ("native", "web", "plain", "cycles", "profile")
    native, web, plain, cycles, profile = [
        json.loads((Path(root) / "reports/benchmarks" / f"uniform-{name}.json").read_text())
        for name in labels
    ]
    _, baseline, snapshot = load_trials(root)
    if (web["snapshot"] != snapshot or len(snapshot) != 48 or cycles["regressions"]
            or cycles["max_bytes"] != 256 * 1048576 or cycles["cycles"] != 10
            or profile["sha256"] != web["modules"]["simd128"]["compact"]["sha256"]):
        raise ValueError("Unexpected uniform dashboard trace or module")
    rows = []
    before, after = [web["memory"]["scalar"][key]["one"]["mounted"][0] for key in KEYS]
    for target in ("scalar", "simd128"):
        modules = web["modules"][target]
        if (modules["stock"] != baseline["modules"][target]["compact"] or
                [web["memory"][target][key]["one"]["mounted"][0] for key in KEYS] != [before, after]):
            raise ValueError("Inconsistent uniform baseline")
        for kind, old_count, digest, old, new in (
            ("gsap", 5, modules["compact"]["sha256"],
             *(web["memory"][target][key]["eight"] for key in KEYS)),
            ("plain", 6, plain["after"][target]["sha256"],
             *(plain[key][target]["memory"] for key in ("before", "after"))),
        ):
            trial = cycles[kind][target]
            if (trial["sha256"] != digest or trial["frames"] != 48 or
                    any(len(old[k]) != old_count or len(new[k]) != 8 for k in ("mounted", "reused"))):
                raise ValueError("Unexpected dashboard capacity")
            for mode in ("normal", "partial", "failed_create"):
                rounds = trial[mode]["rounds"]
                if len(rounds) != 11 or any(r["count"] != 8 or r["peak_bytes"] > cycles["max_bytes"]
                                            for r in rounds):
                    raise ValueError("Unstable dashboard capacity")
        for metric in METRICS:
            paired(web, target, metric)
            cells = []
            for key in KEYS:
                series = [row["results"][target][key]["ns"][metric] for row in web["visits"]]
                p95 = sorted(n for batch in series for n in batch)[113]
                cells.append(f"<td>{median(map(median, series))/1000:.3f} / {p95/1000:.3f}</td>")
            rows.append(f"<tr><th>{target}</th><td>{metric.replace('_',' ')}</td>{''.join(cells)}</tr>")
    bars = "".join(f'<div class="plot-row"><span>{label}</span>'
                   f'<svg aria-hidden="true" width="100%" height="10">'
                   f'<rect width="{value/before*100:.2f}%" height="10" rx="3"/></svg>'
                   f'<span>{value/1048576:.3f} MiB</span></div>'
                   for label, value in (("Eager", before), ("Uniform", after)))
    if native["rows"] != 1000000 or native["jumps"] != 4096:
        raise ValueError("Unexpected native workload")
    costs = []
    for mode in ("eager", "uniform"):
        visits = [r for r in native["visits"] if r["mode"] == mode]
        if len(visits) != 40:
            raise ValueError("Incomplete native trial")
        cells = "".join(f"<td>{median(r[key] for r in visits)/1000:,.3f}</td>"
                        for key in ("init_ns", "jumps_ns", "first_change_ns"))
        costs.append(f"<tr><th>{mode}</th>{cells}</tr>")
    return f'''<h2 id="uniform">A million rows in eight live dashboards</h2>
<figure class="wasm-plot"><figcaption><strong>{(1-after/before)*100:.1f}% less linear memory</strong>
<span>One 760 × 320 dashboard with GSAP · Chromium</span></figcaption>
<div class="plot-group">{bars}</div></figure>
<p>Each dashboard starts with equal row heights. One height now describes the entire list.
Within the same 256 MiB limit, live dashboards rose from five to eight with GSAP
and from six to eight without it. All eight handle slots stayed available through
ten reopen cycles on scalar and SIMD128. These figures measure WebAssembly memory size,
not physical RAM.</p>
<details><summary>Mount time, active frames and the cost of the first edit</summary>
<p>GSAP · µs per operation · median of ten visit medians / pooled p95 across
120 observations. Paired runs alternate process order. SIMD128 active redraw
and idle steps measured slower in this run.</p>
<div class="scroll-table" tabindex="0" role="region" aria-label="Dashboard timings">
<table class="data-tbl"><thead><tr><th>Variant</th><th>Operation</th><th>Eager</th>
<th>Uniform</th></tr></thead><tbody>{''.join(rows)}</tbody></table></div>
<p>Native C · median µs across 40 pairs. The first different height builds both arrays
and requests 16,000,008 bytes. Prefer eager initialization for immediate edits.
The uniform jump batch also took longer here.</p>
<div class="scroll-table" tabindex="0" role="region" aria-label="Native timings">
<table class="data-tbl"><thead><tr><th>Mode</th><th>Init</th><th>4,096 jumps</th>
<th>First change</th></tr></thead><tbody>{''.join(costs)}</tbody></table></div></details>''' + links("uniform", labels)


def release_report(root):
    labels = ("web", "plain", "cycles", "profile")
    web, plain, cycles, profile = [
        json.loads((Path(root) / "reports/benchmarks" / f"release88-{name}.json").read_text())
        for name in labels
    ]
    _, baseline, snapshot = load_trials(root)
    if (web["snapshot"] != snapshot or cycles["regressions"] or
            profile["sha256"] != web["modules"]["simd128"]["compact"]["sha256"]):
        raise ValueError("Unexpected release probe")
    out = ['''<h3>Release recheck · 7d326b9</h3>
<p>The trial above isolates uniform lists at a4ec94a. This second run includes
the renderer changes in 879073b. Both runs compare against c06f3f6. Other tests
overlapped part of the recheck. Median of visit medians in µs with GSAP.</p>
<div class="scroll-table" tabindex="0" role="region" aria-label="Release recheck">
<table class="data-tbl"><thead><tr><th>Variant</th><th>Operation</th>
<th>Baseline</th><th>Release</th></tr></thead><tbody>''']
    for target in ("scalar", "simd128"):
        if web["modules"][target]["stock"] != baseline["modules"][target]["compact"]:
            raise ValueError("Release baseline changed")
        for kind, digest in (("plain", plain["after"][target]["sha256"]),
                             ("gsap", web["modules"][target]["compact"]["sha256"])):
            trial = cycles[kind][target]
            if trial["sha256"] != digest or trial["frames"] != 48:
                raise ValueError("Release module mismatch")
            for mode in ("normal", "partial", "failed_create"):
                if [r["count"] for r in trial[mode]["rounds"]] != [8] * 11:
                    raise ValueError("Release capacity changed")
        for metric in METRICS:
            paired(web, target, metric)
            out.append(f"<tr><th>{target}</th><td>{metric.replace('_',' ')}</td>")
            for key in KEYS:
                value = median(median(v["results"][target][key]["ns"][metric]) for v in web["visits"])
                out.append(f"<td>{value/1000:.3f}</td>")
            out.append("</tr>")
    return "".join(out) + "</tbody></table></div>" + links("release88", labels)


def block_summary(data, target, hashes, browser, *, n_visits=6, blocks=8):
    if (data["modules"] != dict(zip("ab", hashes, strict=True)) or data["target"] != target
            or data["browser"] != browser or len(data["visits"]) != n_visits
            or (data["warmup"], data["blocks"], data["redraws"], data["lifecycles"],
                data["idle_steps"]) != (4, blocks, 96, 8, 32768)):
        raise ValueError("Unexpected block trial")
    visits = []
    for i, visit in enumerate(data["visits"]):
        rows = visit["rows"]
        if len(rows) != blocks or visit["order"] != list("ba" if i % 2 else "ab"):
            raise ValueError("Unbalanced blocks")
        if any(row["a"]["hash"] != row["b"]["hash"] for row in rows):
            raise ValueError("Different frames")
        summary = {}
        for metric in ("active", "idle", "lifecycle"):
            a, b = [[row[key][metric] for row in rows] for key in "ab"]
            if any(not isfinite(x) or x <= 0 for x in a + b):
                raise ValueError("Bad sample")
            summary[metric] = median(a), median(b), median(y-x for x, y in zip(a, b))
        visits.append(summary)
    return {k: tuple(median(series) for series in zip(*(v[k] for v in visits)))
            for k in visits[0]}


def idle_report(root):
    base = Path(root) / "reports/benchmarks"
    data = json.loads((base / "dashboard-idle.json").read_text())
    startup = data["startup"]
    isolated, merged = [json.loads((base / f"{f}-web.json").read_text())
                        for f in ("uniform", "release88")]
    if startup["snapshot"] != merged["snapshot"] or len(startup["snapshot"]) != 48:
        raise ValueError("Changed dashboard")
    rows, bars, profiles = [], [], []
    for target in ("scalar", "simd128"):
        old, trial = [startup["modules"][target][key] for key in KEYS]
        if (old != merged["modules"][target]["compact"] or old["sha256"] == trial["sha256"]
                or trial["bytes"] - old["bytes"] != 14 or trial["max_bytes"] != old["max_bytes"]):
            raise ValueError("Unexpected release pair")
        for metric in METRICS:
            paired(startup, target, metric)
        original, uniform = [isolated["modules"][target][key]["sha256"] for key in KEYS]
        release, candidate = old["sha256"], trial["sha256"]
        renderer = data["render-" + target]["modules"]["b"]
        if len({original, uniform, renderer, release, candidate}) != 5:
            raise ValueError("Missing independent builds")
        for label, pair in (("control", (release, release)), ("list", (original, uniform)),
                            ("render", (original, renderer)), ("both", (original, release)),
                            ("gate", (release, candidate))):
            result = block_summary(data[label + "-" + target], target, pair, startup["browser"])
            cells = "".join(f"<td>{result[k][2]/scale:+.2f}</td>" for k, scale in
                            (("active", 1000), ("idle", 1), ("lifecycle", 1000)))
            rows.append(f"<tr><th>{target}</th><td>{label}</td>{cells}</tr>")
        for label, value in zip(("Before", "After"), result["idle"][:2]):
            bars.append(f'<div class="plot-row"><span>{target} · {label}</span>'
                        f'<svg aria-hidden="true" width="100%" height="10">'
                        f'<rect width="{value/2.5:.2f}%" height="10" rx="3"/></svg>'
                        f'<span>{value:.1f} ns</span></div>')
        samples = []
        for label, digest in (("idle", release), ("after", candidate)):
            p = data[label + "-" + target]
            stat = p["idle"]
            if (p["sha256"] != digest or p["target"] != target or p["interval_us"] != 100
                    or stat["iterations"] != stat["check"] or stat["check"] != 4194304):
                raise ValueError("Unexpected idle profile")
            samples.append(f'{stat["self_samples"].get("gpui_gsap_get", 0)}/{stat["samples"]}')
        profiles.append(f"<li>{target} · {' → '.join(samples)}</li>")
    return f'''<h2 id="dashboard-idle">When the dashboard is still</h2>
<figure class="wasm-plot mount-plot"><figcaption><strong>Time per idle step</strong>
<span>Chromium · GSAP · 32,768 calls per block · 250 ns scale</span></figcaption>
<div class="plot-group">{''.join(bars)}</div></figure>
<p>After the animation engine reports no changes, the web dashboard skips twelve
property reads. The animation lab still checks values after a seek. Each module
grew by 14 bytes. Bars show medians of visit medians. These forced calls measure
JS and WebAssembly work with a stub clock. A sleeping browser normally skips them.</p>
<details><summary>Separate list, renderer and idle changes</summary>
<p>Median paired differences across eight blocks per visit and six visits.
Negative means faster. Each block includes 96 redraws and eight lifecycles.
Control compares two copies of 7d326b9. List, render and both compare a4ec94a,
879073b and 7d326b9 to c06f3f6. Gate compares the new read check with 7d326b9.</p>
<div class="scroll-table" tabindex="0" role="region" aria-label="Dashboard paired changes">
<table class="data-tbl"><thead><tr><th>Variant</th><th>Trial</th><th>Active µs</th>
<th>Idle ns</th><th>Lifecycle µs</th></tr></thead><tbody>{''.join(rows)}</tbody></table></div>
<p>In separate eight-frame bursts, scalar redraw moved from 396.875 to 425 µs and
SIMD128 from 325 to 312.5 µs after the read check. Scalar redraw also slowed
in the renderer trial. Identical modules varied,
so small differences need a repeat. In separate CPU samples, the following
counts landed in gpui_gsap_get before and after the read check.</p>
<ul>{''.join(profiles)}</ul></details>
<p><a href="dashboard-idle.json" download>Download blocks, profiles and startup visits</a></p>'''


def opt18_summary(report):
    """Keep process-level ratios distinct from pooled per-block costs."""
    hashes = {
        "scalar": ["a98c94f21ec56a24dbf119e91ed479beca753a5d7f151662dc2e26bd3e86e171",
                   "5c3ba1e11eaba06d29f67631525bfdc6b313d6f2407018ec53fa697ff7421abc"],
        "simd128": ["5adf42a41ba9aed2256be6add66b7d62278d9308dba9af26e2c8933331e343f0",
                    "c179f6729a38f49efa15f29b649d4ec0069c1511df7aea0c73c4caaaf563c1ae"],
    }
    hashes["control_a"] = [hashes["simd128"][0]] * 2
    hashes["control_b"] = [hashes["simd128"][1]] * 2
    if report.keys() != hashes.keys():
        raise ValueError("Expected both dashboard targets and both controls")
    result = {}
    for target, expected in hashes.items():
        trial = report[target]
        variant = "simd128" if target.startswith("control_") else target
        block_summary(trial, variant, expected, "156.0.8078.79", n_visits=10, blocks=16)
        groups = [v["rows"] for v in trial["visits"]]
        rows = [row for group in groups for row in group]
        if any(arm["hash"] != 2103431473 for row in rows for arm in row.values()):
            raise ValueError("Unexpected end-of-block hash")
        result[target] = {}
        for metric in ("active", "lifecycle", "idle"):
            a, b = [sorted(row[arm][metric] for row in rows) for arm in "ab"]
            if any(isinstance(x, bool) for x in a + b):
                raise ValueError("Expected numeric timings")
            ratios = [[row["b"][metric] / row["a"][metric] for row in group] for group in groups]
            visits = [median(group) for group in ratios]
            # Nearest-rank p95 of 160 block averages. Each visit has 16 paired blocks.
            result[target][metric] = dict(
                p50=(median(a), median(b)), p95=(a[151], b[151]),
                ratio=median(visits), wins=sum(v < 1 for v in visits),
                ties=sum(v == 1 for v in visits), order=(median(visits[::2]), median(visits[1::2])),
                block_order=tuple(median(median(g[(i + first) % 2::2]) for i, g in enumerate(ratios))
                                  for first in (0, 1)),
                block_wins=sum(v < 1 for group in ratios for v in group),
                block_ties=sum(v == 1 for group in ratios for v in group))
    return result
