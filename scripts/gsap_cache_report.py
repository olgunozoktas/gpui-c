"""Report process-level medians separately from tails of timed batches."""
from itertools import permutations
from statistics import median
from gsap_report import distribution

KEYS = ("old", "new", "cache")
CASES = {"idle": "Idle", "sparse": "8 active", "one": "512 × 1", "four": "512 × 4",
         "five": "512 × 5", "lifecycle": "Lifecycle", "dashboard": "Dashboard"}


def summarize(data):
    visits = data["visits"]
    if (len(visits) != 6 or {tuple(v["order"]) for v in visits} != set(permutations(KEYS))
            or len(data["snapshot"]) != 48):
        raise ValueError("Incomplete cache trial")
    for target, name in (("native", "Linux"), ("scalar", "Scalar"), ("simd128", "SIMD128")):
        for case, label in CASES.items():
            if target == "native" and case == "dashboard":
                continue
            rows = [[v["results"][target][case][k] for v in visits] for k in KEYS]
            if len({r[1] for version in rows for r in version}) != 1:
                raise ValueError("Outputs differ")
            centers = [[median(r[2]) for r in version] for version in rows]
            stats = [(median(series), *distribution(version)[1:])
                     for series, version in zip(centers, rows)]
            wins = [sum(x < y for x, y in zip(centers[2], baseline)) for baseline in centers[:2]]
            yield name, case, label, stats, wins


def cache_report(data):
    out = ['''<h2 id="gsap-cache">Four-track animation cache</h2>
<p>We compared the pinned GSAP-C 2.0 with 2.5 and 2.6 in the same GPUI-C adapter.
Version 2.6 stores up to four active properties inside each tween. A fifth
property takes the linked-list path. The extra space is reserved in both cases.</p>
<figure class="wasm-plot"><figcaption><strong>512 tweens · four properties each</strong>
<span>Median step in µs · Lower is better · Scale per platform</span></figcaption>
<div class="trace-grid">''']
    tables = []
    for name, case, label, stats, wins in summarize(data):
        if case == "four":
            high = max(s[0] for s in stats)
            out.append(f'<div class="plot-group"><strong>{name}</strong>')
            for version, (value, _, _) in zip(("2.0 pin", "2.5", "2.6"), stats):
                out.append(f'<div class="plot-row"><span>{version}</span>'
                           f'<svg aria-hidden="true" width="100%" height="10">'
                           f'<rect width="{value/high*100:.3f}%" height="10" rx="3"/></svg>'
                           f'<span>{value/1000:.2f} µs</span></div>')
            out.append("</div>")
        cells = "".join("<td>" + " / ".join(f"{x:,.1f}" for x in series) + "</td>" for series in stats)
        tables.append(f"<tr><th scope='row'>{name} · {label}</th>{cells}"
                      f"<td>{wins[0]}/6 · {wins[1]}/6</td></tr>")
    out.append('''</div></figure>
<details><summary>All 20 workloads · timing and paired wins</summary>
<p>Each cell shows the median of six process medians, then p95 and p99 of 72
batch means in ns/op. Here p99 is the largest batch mean. Wins count processes
where 2.6 was strictly faster than 2.0 and 2.5 respectively.</p>
<div class="scroll-table" role="region" aria-label="Cache timings" tabindex="0">
<table class="data-tbl"><thead><tr><th>Workload</th><th>2.0</th><th>2.5</th>
<th>2.6</th><th>Wins</th></tr></thead><tbody>''')
    out.extend(tables)
    out.append('''</tbody></table></div>
<p>Each process ran one of six revision orders with four warmup batches and
twelve samples per visit. Lifecycle includes 512 immediate cancellations and
validation. Dashboard times eight animated 760 × 320 software redraws per
batch including the WASM call. Browser presentation is excluded.</p></details>''')
    out.append("""<p><strong>Decision · keep 2.0.</strong> Four-property steps in 2.6 used
0.37–0.57% of a 240 Hz frame. Dashboard redraws beat the pin in only three
of six processes on each browser target. Median redraw time rose from 356 to 378 µs
on scalar and fell from 300 to 297 µs on SIMD128. The 2.6 cache adds 72 bytes per
reserved tween over 2.5, including idle slots.</p>
<div class="scroll-table" role="region" aria-label="Memory and file sizes" tabindex="0">
<table class="data-tbl"><thead><tr><th>Bytes</th><th>2.0</th><th>2.5</th>
<th>2.6</th></tr></thead><tbody>""")
    for label, values in (("Native tween", [data["native_bytes"][k]["tween"] for k in KEYS]),
                          ("Default arena", [data["native_bytes"][k]["default"] for k in KEYS]),
                          ("Small arena", [data["native_bytes"][k]["small"] for k in KEYS]),
                          ("Scalar module", [data["sizes"]["scalar"][k] for k in KEYS]),
                          ("SIMD128 module", [data["sizes"]["simd128"][k] for k in KEYS])):
        out.append(f"<tr><th scope='row'>{label}</th>" +
                   "".join(f"<td>{v:,}</td>" for v in values) + "</tr>")
    out.append("""</tbody></table></div><p>Default and small native arenas reserve 2,048
and 256 tweens. Linux x86-64 · Chromium 156 · GPUI-C 0072186 · GSAP-C f234a8d,
67721f0 and dbd6da1. <a href="gsap-cache.json">Download all visits and the shared output trace</a></p>""")
    return "".join(out)
