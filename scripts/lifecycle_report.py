"""Validate block timings before deriving the dashboard lifecycle report."""
from statistics import median


def summarize(data, archive):
    if (data["browser"] != "156.0.8078.79" or data["size"] != [760, 320]
            or (data["warmup"], data["cycles"], data["blocks"], data["frame"]) != (4, 8, 24, 1304567737)
            or data["columns_us"] != ["total", "create", "select_step", "destroy", "trace_wall", "trace_thread"]
            or set(data["targets"]) != {"scalar", "simd128"}):
        raise ValueError("Unexpected lifecycle experiment")
    out = {}
    for target, trial in data["targets"].items():
        if trial["modules"] != archive[target]["modules"]:
            raise ValueError("Wrong release pair")
        for mode in ("plain", "split"):
            if set(trial[mode]) != {"ab", "aa", "bb"}:
                raise ValueError("Missing lifecycle comparison or control")
            for pair, visits in trial[mode].items():
                if [v["order"] for v in visits] != ["ab", "ba"] * 2:
                    raise ValueError("Unbalanced launch order")
                ratios = []
                for visit in visits:
                    if visit["quantum_us"] <= 0 or len(visit["rows"]) != 24:
                        raise ValueError("Invalid clock or missing block")
                    for row in visit["rows"]:
                        if set(row) != {"a", "b"}:
                            raise ValueError("Missing arm")
                        for values in row.values():
                            if (len(values) != (1 if mode == "plain" else 6)
                                    or any(type(x) is not int or x < 0 for x in values) or not values[0]):
                                raise ValueError("Invalid block values")
                            if mode == "split" and (sum(values[1:4]) > values[0] + 2 or not all(values[4:])):
                                raise ValueError("Invalid stage or trace durations")
                    ratios.append(median(r["b"][0] / r["a"][0] for r in visit["rows"]))
                stats = out[target, mode, pair] = dict(ratios=ratios, ratio=median(ratios))
                for arm in "ab":
                    rows = [r[arm] for visit in visits for r in visit["rows"]]
                    # Rank 92 of 96 block averages, including ties at the tail cutoff.
                    threshold = sorted(r[0] for r in rows)[91]
                    result = stats[arm] = dict(p50=median(r[0] for r in rows) / 8,
                                               p95=threshold / 8,
                                               visit_p95=[sorted(r[arm][0] for r in visit["rows"])[22] / 8
                                                          for visit in visits])
                    if mode == "split":
                        slow = [r for r in rows if r[0] >= threshold]
                        result.update(stages=[median(r[i] for r in rows) / 8 for i in (1, 2, 3)],
                                      tail=len(slow), gap_tail=sum(r[4]-r[5] >= 2000 for r in slow),
                                      gap_total=sum(r[4]-r[5] >= 2000 for r in rows),
                                      create_tail=sum(r[1] > max(r[2:4]) for r in slow),
                                      reverse=sum(r[5]-r[4] >= 2000 for r in rows))
    return out


def chart(data, archive):
    stats = summarize(data, archive)
    panels, diagnostics, pairs = [], [], []
    for target, label in (("scalar", "Scalar"), ("simd128", "SIMD128")):
        plain = stats[target, "plain", "ab"]
        split = stats[target, "split", "ab"]
        longest = max(plain[k]["p95"] for k in "ab")
        bars = []
        for arm, rev in zip("ab", ("01bacfe", "7688a6e")):
            times, probe = plain[arm], split[arm]
            for metric in ("p50", "p95"):
                value = times[metric]
                bars.append(f'<div class="plot-row"><span>{arm.upper()} · {metric.upper()}</span>'
                            f'<svg aria-hidden="true" width="100%" height="10">'
                            f'<rect width="{100*value/longest:.3f}%" height="10" rx="3"/></svg>'
                            f'<span>{value/1000:.2f} ms</span></div>')
            diagnostics.append(f'<tr><th scope="row">{label} · {rev}</th>'
                               + "".join(f"<td>{x:,.1f}</td>" for x in probe["stages"])
                               + f'<td>{probe["gap_tail"]}/{probe["tail"]}</td>'
                                 f'<td>{probe["gap_total"]}/96</td></tr>')
        panels.append(f'<div class="plot-group"><div class="plot-name">{label}</div>'
                      + "".join(bars) + '</div>')
        for pair in ("ab", "aa", "bb"):
            item = stats[target, "plain", pair]
            pairs.append(f'<tr><th scope="row">{label} · {pair.upper()}</th>'
                         + "".join(f'<td>{r:.3f}</td>' for r in item["ratios"])
                         + f'<td>{item["ratio"]:.3f}</td></tr>')
    probes = [stats[t, "split", "ab"][arm] for t in ("scalar", "simd128") for arm in "ab"]
    tail = sum(r["tail"] for r in probes)
    creation = sum(r["create_tail"] for r in probes)
    reverse = sum(r["reverse"] for r in probes)
    return f"""<h2 id="dashboard-lifecycle">Where does dashboard startup time go?</h2>
<figure class="wasm-plot matrix-replay" data-gpui-scope="lifecycle" data-gpui-component="benchmark">
<figcaption><strong>Create, draw and close one dashboard</strong>
<span>Chromium 156 · Linux · GSAP-C · 760 × 320 · A 01bacfe → B 7688a6e</span></figcaption>
<p>Each cycle creates a temporary instance alongside an existing dashboard, selects the scene,
draws it and releases it. These timings start after module loading and warmup.
The browser does not present the frame to a screen.</p>
<div class="plot-key">Shorter is faster. Each chart has its own scale. P50 and P95 summarize
96 block averages of eight cycles in four visits, without stage probes.</div>
<div class="trace-grid seek-grid">{"".join(panels)}</div>
<p><strong>Creation already draws a frame.</strong> The public create call paints the default
gallery. Selecting the dashboard and stepping draws another frame. The table separates
these costs in fresh browser sessions. Creation took the most time in {creation} of {tail} blocks
at or above each build’s traced P95. Values are medians in microseconds per cycle.</p>
<div class="scroll-table" tabindex="0" role="region" aria-label="Dashboard stages"
 data-gpui-id="lifecycle-stages" data-gpui-action="scroll">
<table class="data-tbl"><thead><tr><th>Build</th><th>Create</th><th>Select + step</th>
<th>Destroy</th><th>Gap at P95+</th><th>Gap overall</th></tr></thead>
<tbody>{"".join(diagnostics)}</tbody></table></div>
<p>A gap means elapsed time exceeded the marked thread’s CPU time by at least 2 ms over
eight cycles. The two columns count gaps among blocks at or above each traced P95 and
among all traced blocks. In {reverse} of 384 blocks the thread clock exceeded elapsed time by at
least 2 ms. These clocks can disagree. Treat the counts as diagnostic only.
They cannot establish why a block ran slowly.</p>
<details><summary data-gpui-id="lifecycle-order">Check visit order and identical copies</summary>
<p>Each visit alternated 24 pairs of blocks after four warmups. The second slot’s time
divided by the first slot’s time gives a ratio for each pair. Below 1 favors the second
slot. The headers show which slot loaded first. Each cell is a visit median.
AA and BB use identical copies of that build in both slots.</p>
<div class="scroll-table" tabindex="0" role="region" aria-label="Lifecycle ratios"
 data-gpui-id="lifecycle-ratios" data-gpui-action="scroll">
<table class="data-tbl"><thead><tr><th>Slots</th><th>First</th><th>Second</th><th>First</th>
<th>Second</th><th>Median</th></tr></thead><tbody>{"".join(pairs)}</tbody></table></div>
<p>The traced runs include timer and tracing overhead. Short operations can round to zero.
The stage medians come from separate distributions and need not sum to the untraced total.</p></details>
<p><a href="dashboard-lifecycle.json" data-gpui-id="lifecycle-source">Raw block and stage samples (JSON)</a></p>
</figure>"""
