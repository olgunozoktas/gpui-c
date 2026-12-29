"""Render the #82 shipping comparison and report separately measured limits."""
from math import ceil, isfinite
from statistics import median


def interner_report(web, plain, cpu):
    if len(web["visits"]) != 6 or len(web["snapshot"]) != 48 or len(plain["trace"]) != 48:
        raise ValueError("Incomplete string storage comparison")
    versions = ("stock", "compact")
    sizes = [web["memory"]["scalar"][v]["one"]["mounted"][0] for v in versions]
    out = [f'''<h2 id="interner">WebAssembly startup memory · earlier interner trial</h2>
<p>String storage now grows on the first insertion. The application can open more
760 × 320 dashboards under the same 256 MiB maximum. Existing symbols keep their
addresses through growth.</p>
<figure class="wasm-plot"><figcaption><strong>{100*(1-sizes[1]/sizes[0]):.1f}% less linear memory at first mount</strong>
<span>Chromium · One instance · Scalar and SIMD128</span></figcaption><div class="plot-group">''']
    for label, size in zip(("Before", "After"), sizes):
        out.append(f'<div class="plot-row"><span>{label}</span><svg aria-hidden="true" width="100%" height="10">'
                   f'<rect width="{100*size/max(sizes):.2f}%" height="10" rx="3"/></svg>'
                   f'<span>{size/1048576:.2f} MiB</span></div>')
    out.append('''</div></figure>
<div class="scroll-table" role="region" aria-label="Simultaneous dashboards" tabindex="0">
<table class="data-tbl"><thead><tr><th>Configuration</th><th>First load</th>
<th>After teardown</th></tr></thead><tbody>''')
    for v, name, key in zip(versions, ("Before", "After"), ("before", "after")):
        for mode in ("GSAP", "Plain"):
            counts = set()
            for t in ("scalar", "simd128"):
                if web["modules"][t][v]["max_bytes"] != 256 * 1048576:
                    raise ValueError("Unexpected ceiling")
                row = web["memory"][t][v]["eight"] if mode == "GSAP" else plain[key][t]["memory"]
                counts.add((len(row["mounted"]), len(row["reused"])))
            (mounts, reused), = counts
            out.append(f"<tr><th scope='row'>{name} · {mode}</th><td>{mounts}</td><td>{reused}</td></tr>")
    out.append('''</tbody></table></div>
<p>In this earlier trial the plain build lost one slot on remount. See <a href="#remount">current remount results</a>. Both variants retained pages after
teardown. Linear memory measures addressable bytes in the module, excluding
browser and GPU memory. We tested two mount passes and checked stale handles.</p>
<details><summary>Timing, throughput and trade-offs</summary>
<p>Six alternating process pairs, four warmups and twelve samples per visit.
Times in µs show the median of visit medians and pooled p95. Active samples
average eight frames. Idle samples average 32,768 calls. Rendering excludes
display presentation. The release also includes a separate SIMD update.</p>
<div class="scroll-table" role="region" aria-label="Startup and frame cost" tabindex="0">
<table class="data-tbl"><thead><tr><th>GSAP</th><th>Before</th><th>After</th></tr></thead><tbody>''')
    for t in ("scalar", "simd128"):
        for metric, label in (("create", "Create"), ("first_render", "First redraw"),
                              ("active", "Active"), ("idle", "Idle"), ("lifecycle", "Lifecycle")):
            cells = []
            for v in versions:
                rows = [visit["results"][t][v]["ns"][metric] for visit in web["visits"]]
                values = sorted(x for row in rows for x in row)
                if not all(len(row) == 12 for row in rows) or not all(isfinite(x) and x > 0 for x in values):
                    raise ValueError("Bad interner timings")
                p95 = values[ceil(.95 * len(values)) - 1]
                cells.append(f"<td>{median(map(median, rows))/1000:,.3f} / {p95/1000:,.3f}</td>")
            out.append(f"<tr><th scope='row'>{t.upper()} · {label}</th>{''.join(cells)}</tr>")
    out.append('''</tbody></table></div>
<p>Separate Linux CPU test · 100,000 distinct 16-byte keys and ten lookup passes.
Millions of operations per CPU second. The chunked row runs the WASM storage
algorithm compiled for Linux. The default native path keeps virtual reservation.</p>
<table class="data-tbl"><thead><tr><th>Storage</th><th>Insert</th><th>Lookup</th></tr></thead><tbody>''')
    for k, name in (("baseline", "Previous"), ("native", "Native"), ("chunked", "Chunked")):
        series = [r["results"][k] for r in cpu["visits"]]
        if len(series) != 6 or any(r["duplicate_allocs"] or r["destroyed_live_bytes"] for r in series):
            raise ValueError("Unexpected interner allocations")
        values = [median(r[m] for r in series)/1e6 for m in ("insert_ops_s", "duplicate_ops_s")]
        out.append(f"<tr><th scope='row'>{name}</th><td>{values[0]:.2f}</td><td>{values[1]:.2f}</td></tr>")
    out.append('''</tbody></table>
<p>Native insert throughput fell in this run. Duplicate reads stayed allocation-free,
including at growth thresholds. The 64 MiB string budget includes terminators.</p></details>
<p>Raw measurements · <a href="interner.json">Release</a> ·
<a href="interner-isolated.json">Before the SIMD change</a> ·
<a href="interner-plain.json">GSAP disabled</a> · <a href="interner-cpu.json">CPU</a></p>''')
    return "".join(out)
