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
or <a href="../components/accordion/">try both headers</a>.</p>''')
    return "".join(out)
