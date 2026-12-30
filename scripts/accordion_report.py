"""Render the scene 107 release and historical comparisons without client JS."""
from statistics import median


def interval(change):
    return (f'{change["delta"]/1000:+.2f} '
            f'[{change["low"]/1000:+.2f}, {change["high"]/1000:+.2f}]')


def accordion_report(data):
    cases = [r for r in data["summary"] if r["stage"] == "times"]
    if len(cases) != 4:
        raise ValueError("Incomplete Accordion measurements")
    out = ['''<h2 id="accordion-matrix">Accordion · eight individual commands</h2>
<p>Each call to <code>activate</code> commits immediately. Seven focus
changes follow as the commands alternate between two headers. The last
step paints once. The opt-in batch command is excluded.</p>
<figure class="wasm-plot">
<figcaption><span>Chromium · median time through paint</span>
<strong>Eight calls, one paint</strong></figcaption>
<p>80 samples per bar across eight sessions. Lower is faster.
All bars share a scale. The 390 px view uses scalar WASM and the
1360 px view uses SIMD128.</p><div class="trace-grid accordion-grid">''']
    longest = max(r["metrics"][s]["median"] for r in cases for s in ("base","candidate"))
    for r in cases:
        pointer = "Pointer on header" if r["pointer"] == "heading" else "Pointer parked"
        out.append(f'<div class="plot-group"><div class="plot-name">{int(r["width"])} px<b>{pointer}</b></div>')
        for label,site in (("Previous","base"),("Updated","candidate")):
            value = r["metrics"][site]["median"]
            out.append(f'<div class="plot-row"><span>{label}</span><svg aria-hidden="true" width="100%" height="10">'
                       f'<rect width="{100*value/longest:.3f}%" height="10" rx="3"/></svg>'
                       f'<span>{value/1000:.2f} ms</span></div>')
        out.append('</div>')
    out.append('''</div></figure>
<p>Negative changes favor the update. The 95% intervals resample whole
browser sessions. An interval that crosses zero leaves the direction uncertain.</p>
<div class="scroll-table"><table class="data-tbl">
<thead><tr><th>Width · pointer</th><th>Median change (ms)</th>
<th>p95 change (ms)</th><th>Median CPU (ms) · before → after</th></tr></thead><tbody>''')
    for r in cases:
        cpu = []
        for site in ("base","candidate"):
            spans = [s[1] for t in data["trials"] if t["trace"] and t["site"] == site and t["width"] == r["width"]
                     for row in t["rows"] if row["pointer"] == r["pointer"] for s in row["cpu"]]
            cpu.append(median(spans)/1000)
        position = "header" if r["pointer"]=="heading" else "parked"
        out.append(f'<tr><td>{int(r["width"])} · {position}</td>'
                   f'<td>{interval(r["effects"]["median"]["release"])}</td>'
                   f'<td>{interval(r["effects"]["p95"]["release"])}</td>'
                   f'<td>{cpu[0]:.2f} → {cpu[1]:.2f}</td></tr>')
    out.append('''</tbody></table></div>
<p>CPU time covers the renderer main thread in two separate instrumented
sessions. Each recorded burst avoided seven duplicate C focus calls and
seven writes to a closed menu. Instrumentation affects CPU measurements.
All four medians rose. Only the 390 px parked change had an interval excluding zero (+0.32 ms). No p95 interval excluded zero. The chart and table compare 8855ac2 with 62611fb, which includes the
concurrent renderer update. Its worker pool runs on native POSIX builds.
The scalar WASM grew by 7 bytes and SIMD128 by 9.
<a href="accordion-merged.json">Merged build samples and paint checks</a>.</p>
<p>The historical experiment crosses JavaScript and WASM from 96f5f06
and 622d604 on the same docs host. A separate comparison before the
renderer merge isolates the focus and menu changes in 81254df against
8855ac2. Both parked medians fell and both header medians rose. All
intervals through paint included zero in that experiment. See the
<a href="accordion-matrix.json">samples, redirect checks and historical intervals</a>
or <a href="../components/accordion/">try both headers</a>.</p>
<details data-gpui-scope="accordion-replay" class="matrix-replay"><summary data-gpui-id="accordion-replay-toggle">Reproduce the focus check</summary>
<p>During the check, the first header immediately redirects focus to the second.
The earliest adapter moved browser focus but left the first header focused in
the C snapshot. The later adapter kept both in sync. The replay expects this
difference only for the two combinations using the original adapter.</p>
<pre><code>work=$(mktemp -d)
python3 scripts/prepare_accordion_matrix.py "$work/original" --historical-pair
python3 scripts/bench_accordion_matrix.py "$work/original" --smoke
python3 scripts/prepare_accordion_matrix.py "$work/merged" --merged
python3 scripts/bench_accordion_matrix.py "$work/merged" --smoke</code></pre>
<p>Use a full checkout with Pages history. Each short run checks six local
sites at two widths, with and without tracing. Keep these sites local.
The historical timings above come from longer runs.</p></details>''')
    return "".join(out)


def merged_report(data):
    """Show the frozen-host controls separately from the observed release change."""
    cases = [r for r in data["summary"] if r["stage"] == "times"]
    primary = next(r for r in cases if r["width"] == 390 and r["pointer"] == "parked")
    delta = primary["effects"]["median"]["release"]
    finding = ("The repeat did not resolve a direction." if delta["low"] <= 0 <= delta["high"]
               else "The median rose again." if delta["low"] > 0 else "The median fell in this repeat.")
    out = [f'''<h2 id="accordion-repeat">Accordion · checking the 390 px slowdown</h2>
<p>The first comparison found a 0.32 ms increase with the pointer parked.
We repeated both releases alongside four combinations of the adapter and
renderer. The repeat measured <strong>{delta["delta"]/1000:+.3f} ms</strong>
for the same eight commands, including the synchronous frame update.
{finding} The two experiments are reported separately.</p>
<figure class="wasm-plot"><figcaption>390 px · pointer parked · median time in ms</figcaption>
<p>The first four bars use the same documentation code. The last two
use the original published pages.</p>''']
    metrics = primary["metrics"]
    longest = max(m["median"] for m in metrics.values())
    for label,site in (("Original","j0w0"),("Adapter","j1w0"),("WASM","j0w1"),("Both","j1w1"),
                       ("Before","base"),("After","candidate")):
        value = metrics[site]["median"]
        out.append(f'<div class="plot-row"><span>{label}</span><svg aria-hidden="true" width="100%" height="10">'
                   f'<rect width="{100*value/longest:.3f}%" height="10" rx="3"/></svg><span>{value/1000:.3f} ms</span></div>')
    out.append('''</figure>
<div class="scroll-table"><table class="data-tbl">
<caption>Change in median time, ms with paired 95% bootstrap intervals</caption>
<thead><tr><th>Width · pointer</th><th>Adapter only</th><th>WASM only</th>
<th>Both on fixed host</th><th>Published pages</th></tr></thead><tbody>''')
    for row in cases:
        out.append(f'<tr><td>{int(row["width"])} · {row["pointer"]}</td>')
        for key in ("jsOldWasm","wasmOldJs","historical","release"):
            out.append(f'<td>{interval(row["effects"]["median"][key])}</td>')
        out.append('</tr>')
    out.append('''</tbody></table></div>
<p>Negative values mean less time. Each comparison uses eight paired
Chromium sessions with ten measured bursts each. Intervals that include zero
leave the direction uncertain. Widths also change the WASM variant.</p>
<div class="scroll-table"><table class="data-tbl"><caption>390 px parked · separate traced sessions, median µs</caption>
<thead><tr><th>Release</th><th>Dispatch</th><th>WASM step</th><th>Canvas update</th>
<th>Control sync</th><th>Thread CPU</th><th>Wall − CPU</th></tr></thead><tbody>''')
    for label,site in (("8855ac2","base"),("62611fb","candidate")):
        rows = [r for t in data["trials"] if t["trace"] and t["width"]==390 and t["site"]==site
                for r in t["rows"] if r["pointer"]=="parked"]
        values = [median(d for row in rows for d in row["dispatch"])]
        values.extend(median(p[i] for row in rows for p in row["probes"]) for i in (3,4,5))
        values.extend([median(cpu for row in rows for _,cpu in row["cpu"]),
                       median(wall-cpu for row in rows for wall,cpu in row["cpu"])])
        out.append(f'<tr><td>{label}</td>' + ''.join(f'<td>{v:g}</td>' for v in values) + '</tr>')
    out.append('''</tbody></table></div>
<p>Instrumentation adds work. Wall time minus renderer thread CPU includes
waiting and scheduling. These medians do not add up to an end-to-end time.
The measurement stops before compositor and display confirmation.
<a href="accordion-repeat.json">Samples, p95, interactions and trace checks</a> ·
<a href="#accordion-matrix">First experiment</a></p>''')
    return "".join(out)
