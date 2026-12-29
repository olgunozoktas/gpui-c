"""Static adapter comparison. Keep samples grouped by visit for win counts."""
from math import ceil, isfinite
from statistics import median


def distribution(rows):
    if len(rows) != 6 or any(len(row[2]) != 12 for row in rows):
        raise ValueError("Need six visits of twelve batches")
    values = sorted(x for row in rows for x in row[2])
    if not all(isfinite(x) and x > 0 for x in values):
        raise ValueError("Invalid batch mean")
    return median(values), *(values[ceil(len(values) * p) - 1] for p in (.95, .99))


def gsap_report(data):
    labels = {"idle": "Idle", "sparse": "8 active", "dense": "512 active",
              "cancel_mount_destroy": "Lifecycle"}
    out = ['''<h2 id="gsap-pair">Animation adapter · GSAP-C 2.0 vs 2.5</h2>
<p>We kept the existing pin. With 512 active tweens the candidate reduced
median step time on native and scalar WASM. SIMD128 took longer and both modules grew.</p>
<figure class="wasm-plot"><figcaption><strong>512 active tweens</strong><span>Median step in µs · Lower is better</span></figcaption><div class="trace-grid">''']
    details = []
    for key, name in (("native", "Linux"), ("scalar", "Scalar"), ("simd128", "SIMD128")):
        cases = data["results"][key]
        for case, label in labels.items():
            a, b = cases[case]["old"], cases[case]["new"]
            left, right = distribution(a), distribution(b)
            if any(x[1] != y[1] for x, y in zip(a, b)):
                raise ValueError("Output mismatch")
            wins = sum(median(y[2]) < median(x[2]) for x, y in zip(a, b))
            cells = "".join(f"<td>{x:,.2f}</td>" for x in (*left, *right))
            details.append(f"<tr><th scope='row'>{name} · {label}</th>{cells}<td>{wins}/6</td></tr>")
            if case == "dense":
                out.append(f'<div class="plot-group"><strong>{name}</strong>')
                for rev, value in (("2.0 pin", left[0]), ("2.5 test", right[0])):
                    out.append(f'<div class="plot-row"><span>{rev}</span>'
                               f'<svg aria-hidden="true" width="100%" height="10">'
                               f'<rect width="{100 * value / max(left[0],right[0]):.3f}%" height="10" rx="3"/>'
                               f'</svg><span>{value / 1000:.2f} µs</span></div>')
                out.append("</div>")
    out.append('''</div><p>Each pair has its own scale. The candidate used
0.27–0.46% of a 240 Hz frame for this step alone.</p></figure>
<p>The adapter requested 12,320 additional bytes at startup. Scalar grew from 270,132 to
276,518 bytes and SIMD128 from 277,870 to 284,837 bytes. All four builds matched
over 48 dashboard and control steps including focus, activation and sidebar motion.</p>
<details><summary>All workloads and tails · nanoseconds per operation</summary>
<p>Six alternating pairs in one process per platform. Four warmup batches and twelve
timed batches per visit. Percentiles summarize 72 batch means, so p99 is the largest
batch mean. Wins count strictly faster candidate visit medians. Lifecycle covers
creation, 512 bindings with immediate cancellations, one step, validation and teardown.</p>
<div class="scroll-table" role="region" aria-label="Animation timings" tabindex="0"><table class="data-tbl"><thead><tr><th>Workload</th><th>2.0 p50</th><th>2.0 p95</th>
<th>2.0 p99</th><th>2.5 p50</th><th>2.5 p95</th><th>2.5 p99</th><th>2.5 wins</th></tr></thead><tbody>''')
    out.extend(details)
    out.append('''</tbody></table></div></details>
<p>GPUI-C 0072186 · f234a8d vs 67721f0 · AMD EPYC 9V74 · GCC 14.2 · Clang 19 · Chromium 156.
The timed loop excludes painting and presentation. It uses GPUI-C’s adapter.
The separate GSAP-C host API was not linked. <a href="gsap-pair.json">Download paired samples</a>
· Reproduction in BENCHMARKS.md (issue #79)</p>''')
    return "".join(out)
