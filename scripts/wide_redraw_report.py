"""Validate paired WASM runs before publishing charts."""
from statistics import median

PINS = {
    "scalar": ("40f3dfa996cbb20d54b1abe6e5c8606a39d0bb0157da6065955ed86cb82af5d0",
               "b7c7cba3d7a31a5b78e8fc0f6d9ba65c676377ed741945ab2bf142923803c314",
               "6aaf5b8a70a3f15bbddf8c85977d47f529080b8468bf5c899a11df2aa1c8a5cd"),
    "simd128": ("25c60e868ce03bb0d73ae537fcf32f6833e46e734316062fd556eda3898689c0",
                "7fcff6104463bae6ba72d378d27da6cd89ecd67b805da7d7ee903eae27f67f39",
                "fb9625d451274c5b21f5dd8d8f64be7b0461d836b6988d91f83bee621d318d3f"),
}
CASES = [(scene, width) for width in (1023, 1024, 1440) for scene in (1, 111)]
ORDER = ("AB", "AA", "BA", "BB", "BA", "AB", "BB", "AA")
SIZES = {"scalar": (306700, 307918, 306788), "simd128": (320225, 321509, 320611)}
HASHES = dict(zip(CASES, (3052423465, 3972321563, 513123522, 3289583691, 2967575527, 3843123485)))


def visit_ratio(blocks, order):
    if len(blocks) != 8 or any(len(pair) != 2 or any(
            type(t) is not int or not 0 < t < 2**53 for t in pair) for pair in blocks):
        raise ValueError("Expected eight paired block times")
    return median(a / b if order == "BA" else b / a for a, b in blocks)


def summarize(data, patched):
    expected = {}
    for variant, pins in PINS.items():
        for index, tag in enumerate("AB", int(patched)):
            expected[variant + tag] = [pins[index], SIZES[variant][index]]
    if (data["modules"] != expected or data["browser"] != "156.0.8078.79"
            or (data["height"], data["warmup"], data["frames"]) != (720, 2, 8)
            or len(data["runs"]) != 2 * len(ORDER)):
        raise ValueError("Unexpected WASM comparison")
    samples = {(v, case): ([], []) for v in PINS for case in CASES}
    runs = iter(data["runs"])
    for index, order in enumerate(ORDER):
        for variant in list(PINS)[::(-1 if index % 2 else 1)]:
            run = next(runs)
            cases = CASES[::(-1 if index in (2, 3, 5, 7) else 1)]
            if (run["variant"], run["order"], len(run["cases"])) != (variant, order, len(cases)):
                raise ValueError("Unexpected visit")
            for key, row in zip(cases, run["cases"]):
                scene, width = key
                if (row["scene"], row["width"], row["nodes"], row["hash"]) != (
                        scene, width, 7 if scene == 1 else 131, HASHES[key]):
                    raise ValueError("Unexpected redraw output")
                blocks = row["times"]
                ratio = visit_ratio(blocks, order)
                samples[variant, key][order[0] == order[1]].append(ratio)
    return samples


def chart(original, direct):
    from performance_charts import _figure
    html = """<h2 id="wide-redraw">How does framebuffer width affect redraws?</h2>
<p>At 1,024 pixels OPT-19 can draw dense tiles into a temporary buffer and then copy
them back. The first comparison introduces this path. The second restores direct writes
in WebAssembly. The native renderer keeps the buffer.</p>
<p>At 1,440 pixels direct writes reduced paired table time by about 21% in scalar and 16%
in SIMD128. At 1,023 pixels the scalar dashboard took 28% longer in the direct build
even though neither build could use the buffer. See the isolated repeat below.</p>
<p>Chromium 156 on Linux, GSAP enabled, 720 pixels high. Each block toggles the dashboard
sidebar once or scrolls the table 24 pixels per frame. Eight redraws include JavaScript
and frame checks. Pixel and semantic ID comparisons run between blocks. Startup and
display latency are excluded.</p>"""
    for patched, data, name, title in (
            (False, original, "wide-opt19", "OPT-19 vs earlier build"),
            (True, direct, "wide-direct", "Direct writes vs OPT-19")):
        results = summarize(data, patched)
        for variant in PINS:
            rows = []
            controls = []
            for case in CASES:
                ratios, same = results[variant, case]
                controls.extend(same)
                label = "Dashboard" if case[0] == 1 else "Table"
                rows.append((f"{label} · {case[1]}", median(ratios)))
            i = int(patched)
            sizes = SIZES[variant]
            html += _figure(
                f"{title} · {variant.upper()}",
                f"Module size in bytes · {sizes[i]:,} → {sizes[i+1]:,}",
                "Time ratio by scene and width (px)", rows, "×",
                f"Same-build controls ranged from {min(controls):.2f}× to {max(controls):.2f}× "
                "across these workloads. Treat small differences cautiously.",
                name, series=variant, digits=3,
                key="1.000× means equal time · Shorter is faster")
    return html + """<p>Each bar is the median of four visit ratios. Each visit uses the median
of eight paired block ratios after two warmups. We reverse the build order for two visits.
At 1,023 pixels the buffer is ineligible. Wider scenes can still draw directly depending
on tile density. These measurements compare complete builds and do not count buffered tiles.</p>"""


def repeat_chart(data):
    from performance_charts import _figure
    modules = {"scalar" + tag: [PINS["scalar"][i], SIZES["scalar"][i]]
               for i, tag in enumerate("AB", 1)}
    orders = ORDER[::-1] + ORDER
    if (data["modules"] != modules or data["browser"] != "156.0.8078.79"
            or (data["height"], data["warmup"], data["frames"]) != (720, 2, 8)
            or len(data["runs"]) != len(orders)):
        raise ValueError("Unexpected dashboard repeat")
    phases = [([], []) for _ in range(4)]
    for order, run in zip(orders, data["runs"]):
        if (run["variant"], run["order"], len(run["cases"])) != ("scalar", order, 1):
            raise ValueError("Unexpected repeat order")
        row = run["cases"][0]
        if (row["scene"], row["width"], row["nodes"], row["early"], row["hash"],
                len(row["times"])) != (1, 1023, 7, HASHES[1, 1023], HASHES[1, 1023], 32):
            raise ValueError("Unexpected repeat state")
        for i, phase in enumerate(phases):
            phase[order[0] == order[1]].append(visit_ratio(row["times"][8*i:8*i+8], order))
    rows = [(f"Blocks {8*i+1}–{8*i+8}", median(paired))
            for i, (paired, _) in enumerate(phases)]
    controls = [v for _, same in phases for v in same]
    return _figure(
        "Repeating the 1,023 px dashboard", "Scalar · direct writes vs OPT-19",
        "Paired time ratio after two warmup blocks", rows, "×",
        "We isolated the dashboard in 16 fresh Chromium sessions, reversing the original "
        "order schedule for the first eight. Each bar summarizes eight cross-build visits. "
        f"The other eight used identical builds and ranged from {min(controls):.2f}× to "
        f"{max(controls):.2f}× across phases. Later blocks show sustained work. "
        "The early slowdown did not repeat. The final phase took about 14% longer, within the observed control range. We did not instrument browser compilation.", "wide-repeat", digits=3,
        key="1.000× means equal time · Shorter is faster")
