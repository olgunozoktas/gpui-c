"""Derive the explicit scene comparison from the measured release files."""
from statistics import median

MODULES = {
    "scalar": (("5c3ba1e11eaba06d29f67631525bfdc6b313d6f2407018ec53fa697ff7421abc", 306261),
               ("40f3dfa996cbb20d54b1abe6e5c8606a39d0bb0157da6065955ed86cb82af5d0", 306700)),
    "simd128": (("c179f6729a38f49efa15f29b649d4ec0069c1511df7aea0c73c4caaaf563c1ae", 319786),
                ("25c60e868ce03bb0d73ae537fcf32f6833e46e734316062fd556eda3898689c0", 320225)),
}


def summarize(data):
    if (data["browser"] != "156.0.8078.79" or data["size"] != [760, 320]
            or (data["frame"], data["warmup"], data["cycles"], data["blocks"]) != (1304567737, 4, 8, 24)
            or data["targets"].keys() != MODULES.keys()):
        raise ValueError("Incompatible first paint trial")
    result = {}
    for target, modules in MODULES.items():
        record = data["targets"][target]
        if record["modules"] != {k: dict(sha256=h, bytes=n) for k, (h, n) in zip("ab", modules)}:
            raise ValueError("Wrong first paint releases")
        for pair in ("ab", "aa", "bb"):
            visits = record[pair]
            if [v["order"] for v in visits] != [[0, 1], [1, 0]] * 3:
                raise ValueError("Unbalanced first paint order")
            groups = [v["block_us"] for v in visits]
            for group in groups:
                if len(group) != 24 or any(len(row) != 2 or any(type(x) != int or x <= 0 for x in row)
                                           for row in group):
                    raise ValueError("Invalid paired block")
            ratios = [median(b/a for a, b in group) for group in groups]
            costs = [sorted(row[k]/8 for group in groups for row in group) for k in (0, 1)]
            result[target, pair] = dict(p50=[median(c) for c in costs], p95=[c[136] for c in costs],
                                        visits=ratios, ratio=median(ratios), wins=sum(r < 1 for r in ratios))
    return result


def chart(data):
    stats = summarize(data)
    panels, rows = [], []
    max_time = max(max(stats[t, "ab"]["p50"]) for t in MODULES)
    for target, name in (("scalar", "Scalar"), ("simd128", "SIMD128")):
        ab = stats[target, "ab"]
        bars = "".join(
            f'<div class="plot-row"><span>{label}</span><svg aria-hidden="true" width="100%" height="10">'
            f'<rect width="{100*v/max_time:.3f}%" height="10" rx="3"/></svg><span>{v:,.1f} µs</span></div>'
            for label, v in zip(("Gallery", "Direct"), ab["p50"]))
        tail = " → ".join(f"{v:,.1f}" for v in ab["p95"])
        panels.append(f'<div class="plot-group"><div class="plot-name">{name}</div>'
                      f'<small>P95 · {tail} µs</small>{bars}</div>')
        rows.append(f'<tr><th scope="row">{name}</th><td>{ab["wins"]}/6</td>'
                    + "".join(f'<td>{stats[target,pair]["ratio"]:.3f}</td>' for pair in ("ab", "aa", "bb"))
                    + '</tr>')
    return f"""<h2 id="scene-mount">How much does the extra gallery frame cost?</h2>
<figure class="wasm-plot matrix-replay" data-gpui-scope="scene-mount" data-gpui-component="benchmark">
<figcaption><strong>Opening a dashboard in one paint</strong>
<span>Linux Chromium 156 · GSAP-C · 760 × 320 · 7688a6e → 9fa3507</span></figcaption>
<p>Previously the loader painted the gallery before drawing the requested dashboard.
An explicit scene now starts the animation clock and draws the dashboard once.
The default gallery and the diagnostics screen retain their original behavior.</p>
<div class="plot-key">Median time per create, first dashboard frame and destroy cycle.
Shorter is faster. P95 uses 144 block averages per build.</div>
<div class="trace-grid seek-grid">{"".join(panels)}</div>
<details><summary data-gpui-id="scene-mount-controls">Compare paired visits and identical builds</summary>
<p>Each visit alternates 24 pairs of eight cycles after four warmups, with one other dashboard live
per module. Divide the second time by the first in each pair, take the median per visit, then the median
across six visits. Below 1 favors the second build. The final two columns repeat the test with identical modules.</p>
<div class="scroll-table" tabindex="0" role="region" aria-label="Mount comparisons" data-gpui-id="scene-mount-table"
 data-gpui-action="scroll"><table class="data-tbl"><thead><tr><th>Target</th><th>Direct faster</th>
<th>Direct / gallery</th><th>Gallery / gallery</th><th>Direct / direct</th></tr></thead>
<tbody>{"".join(rows)}</tbody></table></div>
<p>Each WASM module grew by 439 bytes. Timings exclude download, compilation, DOM updates and screen presentation.
The harness checks the dashboard frame hash and frame allocation count outside the timed loops.</p></details>
<p><a href="scene-mount.json" data-gpui-id="scene-mount-samples">Raw paired samples and module hashes (JSON)</a></p>
</figure>"""
