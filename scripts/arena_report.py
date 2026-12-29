"""Private adapter memory trial. Separate the elevated ceiling from shipping timings."""
from math import ceil, isfinite
from statistics import median

VERSIONS = ("stock", "compact")


def arena_report(data, large):
    visits = data["visits"]
    if (len(visits) != 6 or data["snapshot"] != large["snapshot"] or
            len(data["snapshot"]) != 48 or data["samples"] != 12):
        raise ValueError("Incomplete arena trial")
    out = ['''<h2 id="animation-memory">Animation memory per instance</h2>
<p>GPUI-C now reserves one slot each for custom timing curves, motion paths and SVG
morphs in its private GSAP-C build. The adapter uses built-in curves and exposes
none of those three registration APIs. All 1,024 bindings and 2,048 tweens remain available
with default settings.</p>
<figure class="wasm-plot"><figcaption><strong>55.7% less requested memory</strong>
<span>Linux x86-64 · default adapter including the engine · bytes</span></figcaption>
<div class="plot-group">''']
    for name, amount in (("Stock", 3715376), ("Compact", 1645952)):
        out.append(f'<div class="plot-row"><span>{name}</span>'
                   f'<svg aria-hidden="true" width="100%" height="10">'
                   f'<rect width="{amount/3715376*100:.3f}%" height="10" rx="3"/></svg>'
                   f'<span>{amount:,}</span></div>')
    out.append('''</div></figure>
<p>The savings are smaller across a full web application. Both scalar and SIMD128
could mount two simultaneous 760 × 320 dashboards with the shipping 256 MiB limit.
We relinked the same objects with a 1 GiB maximum for the eight-instance experiment only.</p>
<div class="scroll-table" role="region" aria-label="WASM linear memory" tabindex="0">
<table class="data-tbl"><thead><tr><th>Linear memory</th><th>Stock</th>
<th>Compact</th></tr></thead><tbody>''')
    for trial, count, cap, label in ((data, 1, 256, "One instance"), (data, 2, 256, "Two instances"),
                                     (large, 8, 1024, "Eight · experiment")):
        cells = []
        for v in VERSIONS:
            measurement = trial["memory"]["scalar"][v]["one" if count == 1 else "eight"]
            for t in ("scalar", "simd128"):
                other = trial["memory"][t][v]["one" if count == 1 else "eight"]
                if (trial["modules"][t][v]["max_bytes"] != cap * 1048576 or
                        len(other["mounted"]) != count or len(other["reused"]) != count or
                        other["mounted"] != measurement["mounted"]):
                    raise ValueError("Unexpected memory profile")
            cells.append(f'<td>{measurement["mounted"][-1]/1048576:.2f} MiB</td>')
        out.append(f"<tr><th scope='row'>{label}</th>{''.join(cells)}</tr>")
    out.append('''</tbody></table></div>
<p>Linear memory stays allocated after teardown for reuse. These figures measure
the first mount sequence before another allocation attempt. They exclude the browser
and GPU. The scalar module shrank by 698 bytes and SIMD128 by 663 bytes.</p>
<details><summary>Creation, first paint and animation timings</summary>
<p>Six alternating pairs of fresh Chromium processes. Each cell reports the median
of visit medians and pooled p95 in µs. Four warmups and twelve timed samples per
visit. Active samples average eight redraws. Idle samples average 32,768 steps.
Lifecycle includes creation, dashboard selection, first redraw and destruction.
These CPU timings exclude display presentation.</p>
<div class="scroll-table" role="region" aria-label="Adapter timings" tabindex="0">
<table class="data-tbl"><thead><tr><th>Workload</th><th>Stock</th><th>Compact</th></tr></thead><tbody>''')
    for t in ("scalar", "simd128"):
        for k, label in (("create", "Create"), ("first_render", "First redraw"),
                         ("active", "Active"), ("idle", "Idle"), ("lifecycle", "Lifecycle")):
            cells = []
            for v in VERSIONS:
                rows = [visit["results"][t][v]["ns"][k] for visit in visits]
                values = sorted(x for row in rows for x in row)
                if any(len(row) != 12 for row in rows) or not all(isfinite(x) and x > 0 for x in values):
                    raise ValueError("Invalid timing series")
                p95 = values[ceil(.95 * len(values)) - 1]
                cells.append(f"<td>{median(map(median, rows))/1000:,.3f} / {p95/1000:,.3f}</td>")
            out.append(f"<tr><th scope='row'>{t.upper()} · {label}</th>{''.join(cells)}</tr>")
    out.append('''</tbody></table></div></details>
<p>First redraw medians rose by 50 µs on scalar and 75 µs on SIMD128. Active scalar
p95 rose from 487.5 to 512.5 µs. Active SIMD128 p95 fell from 487.5 to 425 µs. At this timer resolution, memory savings are
the clearest result. <a href="arena.json">Shipping measurements</a> ·
<a href="arena-eight.json">Eight-instance experiment</a></p>''')
    return "".join(out)
