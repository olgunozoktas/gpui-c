# GPUI-C Benchmarks & Statistical Reports

## Default theme CSS footprint

From 9bf42cc to the shared theme, kit.css grew from 3,086 to 4,502 bytes,
or 1,148 to 1,457 bytes with Python gzip level 9. Including shell.css and
account.css the three independently compressed files grew by 411 bytes.
These are local file sizes, not measured HTTP transfers. No WASM changes.
The C and CSS defaults agree on 42 values. White primary button text
has 6.40:1 contrast in light mode and 5.32:1 in dark mode at rest,
computed from opaque sRGB defaults by scripts/check_theme_web.py.

## Web · account and date range interactions

Run `python3 scripts/bench_forms.py` on the generated gallery. Chromium 156
headless on Linux EPYC 9V74, 1360 × 900. Two warm-up blocks then 20 blocks
of 50 operations. Median and nearest-rank p95 of block means in ms.

| Synchronous operation | Median | p95 |
| --- | ---: | ---: |
| Resubmit empty login form | 1.441 | 2.490 |
| Select a full month and clear | 1.445 | 2.452 |

[Raw blocks](reports/benchmarks/forms.json). Includes immediate DOM and agent
updates. Excludes deferred observers, display and network. No speedup claim.

## Web · jumping within one million rows (#6)

Median / p95 in milliseconds, Chromium 156 headless on Linux (EPYC 9V74), 760 × 320 canvas.

| API | Scalar | SIMD128 |
| --- | ---: | ---: |
| scrollToRow | 1.5 / 5.0 | 1.7 / 6.2 |
| setPropF32 | 1.3 / 7.5 | 1.4 / 6.4 |

Run `python3 scripts/bench_list_actions.py` after building the site. One warm-up pair, then eight pairs of 16 jumps alternating API order. Timing includes synchronous drawing and DOM changes and excludes browser presentation. Row addressing costs more at the median here. Tail samples vary. This compares two GPUI-C APIs, with no Rust baseline. [Raw samples, destinations and WASM hashes](reports/benchmarks/list-actions.json).

## Linux desktop vs Zed GPUI 0.3.0

**CPU software rendering on Mesa llvmpipe, with Xvfb for windows.** This host has no physical GPU. Both sides use the same CPU set. Values are medians of eight alternating round medians. Lower is better. Ratios divide GPUI by GPUI-C.

| Workload | GPUI-C | Zed GPUI | Ratio | C wins |
|---|---:|---:|---:|---:|
| Render pass only · driver queries | 0.460 ms | 1.445 ms | 3.14× | 8/8 |
| Vulkan rectangles → RGBA vs wgpu | 0.734 ms | 2.189 ms | 2.98× | 8/8 |
| Software SIMD → RGBA vs wgpu | 0.174 ms | 2.189 ms | 12.57× | 8/8 |
| Open to X11 MapNotify | 0.966 ms | 156.893 ms | 162.48× | 8/8 |
| Open to first cyan center pixel | 17.809 ms | 184.542 ms | 10.36× | 8/8 |
| Shape 64 repeated lines | 0.391 µs | 7.161 µs | 18.31× | 8/8 |
| Shape 64 new lines | 0.206 ms | 1.273 ms | 6.18× | 8/8 |
| Shape 63 reused lines and one new line | 10.916 µs | 27.293 µs | 2.50× | 8/8 |
| 50K rows · anonymous RSS increase | 784 KiB | 3,724 KiB | 4.75× | 8/8 |
| 500K rows · anonymous RSS increase | 7,816 KiB | 36,956 KiB | 4.73× | 8/8 |

The optional Vulkan 1.3 surface handles opaque integer rectangles. Zed uses its general-purpose wgpu renderer. The pass test excludes readback. Both RGBA rows include an owned image and compare against the same GPUI run. All 40 dashboard images matched byte for byte. Window timings exclude app startup and monitor latency. Glyph ID hashes matched for 3,392 glyphs per batch, with total advances of 32,701 px in C and 32,674.5 px in GPUI. Memory covers the incremental cost of a live list, excluding application baseline and VRAM.

[Reproduce the desktop suite](benchmarks/upstream/README.md#linux-desktop-suite) · [Raw measurements](reports/benchmarks/desktop.json) · [Interactive report](https://olgunozoktas.github.io/gpui-c/performance/#desktop)

## Direct comparison with Zed GPUI 0.3.0

The Rust executable links the published gpui crate. One AMD EPYC 9V74 CPU thread, eight alternating rounds, 32 timed samples per round after eight warmups. Values are medians of round medians per workload. Lower is faster.

| Workload | GPUI-C µs | GPUI 0.3.0 µs | GPUI / C | C wins |
|---|---:|---:|---:|---:|
| Open a 50K-row log · Create, scroll and release | 126.697 | 732.330 | 5.78× | 8/8 |
| Scroll down and back · 512 wheel movements | 3.585 | 178.944 | 49.91× | 8/8 |
| Jump through the log · 512 long scrolls | 3.805 | 609.311 | 160.13× | 8/8 |
| Restore saved positions · 512 row anchors | 2.784 | 93.408 | 33.55× | 8/8 |
| Editor hover · 706 targets · 16 pointer moves | 8.332 | 71.774 | 8.61× | 8/8 |
| Dashboard scene · 12 charts · 769 quads | 12.629 | 130.052 | 10.30× | 8/8 |

The list uses fixed 24 px rows and compares GPUI-C's uniform shortcut with GPUI ListState. GPUI performs additional overlap tracking and sorting during scene construction. This is a CPU comparison without windowing, text shaping, GPU drawing or screen presentation.

[Method and reproduction](benchmarks/upstream/) · [Raw samples and checksums](reports/benchmarks/upstream.json) · [Performance Lab](https://olgunozoktas.github.io/gpui-c/performance/#upstream)

## Native control lookup

[Standalone C99 / C++11 header](include/gpui/id_index.h) and
[measurements](reports/benchmarks/agent-index.json). Run `build/release/bench_agent`.
One AMD EPYC 9V74 CPU thread, GCC 14.2. For each size, eight rounds
alternate scan and indexed window lookups, with 65,536 shuffled queries
and 8,192 misses per sample. Odd keys hit and adjacent even keys miss.
Times are medians in ns. The separate header-only loop returns positions.
Rebuild includes reset, inserting every key and checking a result, averaged
over 1,024 iterations per round. Neither lookup includes painting or IPC.

| Nodes | Scan | Window API | Scan / window | Header | Rebuild |
|---:|---:|---:|---:|---:|---:|
|8|14.18|5.47|2.59×|1.88|31.7|
|64|35.64|5.25|6.79×|1.73|76.1|
|256|81.11|5.18|15.67×|1.77|234.0|
|512|152.43|6.99|21.81×|2.91|658.0|

### Growing index and headless window

[Portable benchmark](https://github.com/olgunozoktas/gpui-c/tree/agent-id)
and [raw results](reports/benchmarks/agent-map.json). On one EPYC 9V74 thread,
10M IDs used 147,108,864 retained array bytes. Median mixed lookup took
104.225 ns versus 1,201.745 ns for binary search, seven 262,144-query
batches with 25% misses. This measures the index alone.

Run `taskset -c 2 scripts/bench_agent_scale.sh` after building release.
[One headless run](reports/benchmarks/agent-scale.json) of 1M semantic
nodes averaged 58.083 ns per query with 12.5% misses. The first two frames
took 566 and 574 ms as the two buffers were populated. A full traversal
with 1,000 updates took 111 ms and 10,000 removals took 129 ms.
The benchmark verifies every ID after each frame. It omits per-node
drawing, DOM creation, device delivery and interprocess calls. Virtualize
large lists. These times cannot predict GPU performance.

### Sparse updates to stable custom trees

Use `taskset -c 2 python3 scripts/bench_agent_patch.py` after a release build.
[Raw samples and summary](reports/benchmarks/agent-patch.json) for d2e612e on
Linux x86-64, one AMD EPYC 9V74 thread, GCC 14.2, benchmark compiled with
`-std=c23 -O3 -DNDEBUG`. Four paired rounds alternate process order. Each
process reserves both banks, emits one million custom labels, then warms up
with one unchanged frame and one update. Each path contributes 24 measured
frames per workload. P50 is the conventional median and P95 uses nearest rank.

| Warm headless frame | Full p50 / p95 ms | Patch p50 / p95 ms |
|---|---:|---:|
| No semantic changes | 112.393 / 157.136 | 0.609 / 0.874 |
| Toggle 1,000 known values | 131.987 / 170.519 | 0.795 / 1.524 |

The caller knows which records changed. Timing includes record construction,
a 1000 × 1000 headless frame and publication. Each frame is followed by a
full ID, value and revision check outside the timer, which can warm caches.
There is no per-node drawing, change discovery, DOM or device transport.
Both paths use the same renderer and lookup implementation. One million
lookups with 12.5% misses averaged 95.74 and 68.70 ns per query respectively
(median of four batch means).

Median process peak RSS recorded **before structural changes** fell from
280,790 to 159,872 KiB. Both paths reserve the same virtual capacity.
Sparse writes avoid touching most pages in the spare bank. This advantage
can disappear after full rebuilds. Removing the final 10,000 nodes required
full emission in both paths and took 147.56 ms after full updates versus
288.65 ms after patches. Budget for first touch when returning to full
emission. Initial builds run identical code and varied between 154 and
572 ms. Neither startup nor lookup differences establish a speedup. The
first patch after two full presentations may clear a populated spare
index. The stable workload here starts after only one full presentation.

## Agent controls in Chromium

Three unchanged checkbox nodes, Chromium 156.0.8078.79. Reusing keyed nodes
took 12.1 µs per sync vs 58.2 µs when clearing and recreating the same nodes.
The test in scripts/test_ui_kit.py alternates order for twelve rounds of
500 synchronizations after two warmup rounds and checks identical markup.
This measures the DOM update only, excluding WASM painting, layout and GPU
presentation. [Samples](reports/benchmarks/agent-dom.json)

## Passive pointer motion · 9674fdd to f86ae2e

Published baseline 7dc3ff8, Node 24.22.3, AMD EPYC 9V74 logical CPU 2.
Scene 102 at 760 × 320, GSAP enabled. Each trace is 96 pointer calls and
96 steps. Sweep crosses each switch once. Crossings jump directly between
the three rows, requiring a new paint every time. All 96 framebuffers and
semantic node sequences matched in the untimed parity pass for each case.

| Trace | Theme | Paints | Scalar ms | SIMD128 ms | Paired change scalar / SIMD128 |
| --- | --- | ---: | ---: | ---: | ---: |
| Sweep | Light | 96 → 6 | 27.31 → 1.88 | 20.63 → 1.54 | −92.53% / −92.91% |
| Sweep | Dark | 96 → 6 | 24.21 → 1.76 | 19.29 → 1.39 | −92.85% / −92.42% |
| Crossings | Light | 96 → 96 | 22.60 → 22.38 | 18.39 → 16.78 | +2.70% / +1.10% |
| Crossings | Dark | 96 → 96 | 23.71 → 26.04 | 18.69 → 19.80 | +4.17% / +3.17% |

Four fresh processes alternated module startup order. Two warmup traces
then 16 rotated and reversed rounds per case. Times are medians of process
medians. Paired changes compute the percentage within a round before
taking the within-process and across-process medians. The two estimators
can disagree under noise. Positive is slower. Crossing timings varied by
process and suggest a possible cost when everything must repaint.
The limited sample cannot establish a general speedup. The first forward
trial preceded the addition of --reverse and is marked reverse=false.
The calls include status checks and allocation counter reads, excluding
presentation, DOM synchronization and the initial frame. No measured
step allocated. Each GSAP module grew 390 bytes.

[Raw trace totals, paired changes and p95](reports/benchmarks/pointer-trace.json).
[Forced redraws](reports/benchmarks/pointer-forced.json) separately measure
steps after selecting the same scene before each update, outside timing.
All 20 scenes agreed on the sampled final hashes. The forced switch
workload uses the catalog defaults. Higher forced timings were observed
for both variants of the switch, so the sweep benefit is from fewer paints.

See TESTING.md for reference binaries. Run the following in Bash after
building both web-gsap variants and extracting the baseline:

```bash
for i in 0 1 2 3; do
  flags=()
  if (( i % 2 )); then flags=(--reverse); fi
  taskset -c 2 node benchmarks/pointer_trace.mjs "${flags[@]}" \
    build/idle-reference/{scalar,simd128}.wasm \
    dist/web-gsap/gpui-c-{scalar,simd128}.wasm > "build/run$i.json"
done
python3 benchmarks/summarize_pointer.py build/run{0..3}.json
```

## Switch phase profile · 24 paired processes

The large scalar median change in the earlier 40-round run did not persist.
We used the same GSAP releases, from Pages commits 32d56ba and f516bef.
On an AMD EPYC 9V74, Linux CPU 2, Node 24.22.3, 760 × 320, the new
scalar step was faster in 12 of 24 pairs. When the old scalar started
first the median paired change was +2.83%, versus −2.38% with the new one
first. The evidence does not isolate a consistent regression to the palette.

| Work | Old µs | New µs | Paired change | Nominal 97.73% interval |
| --- | ---: | ---: | ---: | ---: |
| Scalar step | 182.99 | 185.59 | +0.18% | −3.91% to +5.26% |
| Scalar renderer | 172.84 | 177.83 | +1.17% | −4.49% to +7.64% |
| Three-switch loop (probe) | 3.08 | 3.11 | +2.42% | −3.54% to +7.54% |
| Scalar idle | 0.775 | 0.734 | +0.77% | −14.27% to +14.82% |
| SIMD128 step | 134.98 | 139.92 | +1.20% | −2.56% to +9.73% |
| SIMD128 renderer | 125.45 | 128.34 | +1.04% | −0.66% to +8.11% |

Times are medians of process medians. Compute new/old − 1 within each
fresh process before taking the median change. The interval uses the
seventh and eighteenth ordered changes, assuming independent continuous
pairs with a common median. CPU contention and order effects limit this
assumption. Frame tails remain noisy. Median per-process step p95 was
892.9 → 853.1 µs scalar and 610.5 → 822.2 µs SIMD128.

Each process rotated or reversed six module positions. The first draw
and in-process compilation, instantiation and scene setup are recorded
separately. After 20 parity frames and 100 warmups per module, eight
alternating blocks used four warmups and 16 timed pointer redraws each.
Idle samples average 128 calls per block. Timed steps exclude input
dispatch and browser presentation. Renderer markers surround binning,
dirty checks, tile clears and rasterization. Separate scalar probes add
two clock calls around the three switches, labels and separators. Clock
overhead is included. The probe is a subset of preparation and its values
must not be added to the step. Each unmodified scalar rebuild matched
the published bytes. Full-frame digests matched scalar, SIMD128 and
probes for the 20 positions within each revision.

With local main and gh-pages histories, offline GSAP dependency, Python 3,
Clang/LLD 19.1.7, CMake, Ninja and Node 24, run from the repository root:

```sh
python3 benchmarks/build_switch_probe.py build/switch-profile
python3 benchmarks/switch_profile.py build/switch-profile --cpu 2 > build/profile.json
python3 benchmarks/test_switch_profile.py
```

Use a fresh directory for each run. The replay test checks the
[recorded samples](reports/benchmarks/switch-profile.json). Use
`--summarize-only` with a previously collected directory to replay a local run.

## Control contrast and redraws · 8431de7 to ea00771

Linux, AMD EPYC 9V74, CPU 2, Node 24.22.3, 760 × 320 WASM with GSAP.
Median of 40 round medians in µs. Four warmup and 16 timed pointer redraws
per round, alternating module order. Excludes browser presentation.

| Control | Scalar before | Scalar after | SIMD128 before | SIMD128 after |
| --- | ---: | ---: | ---: | ---: |
| Switch | 178.3 | 219.8 | 141.7 | 141.5 |
| Slider | 314.6 | 326.3 | 263.4 | 250.8 |
| Progress | 153.7 | 154.6 | 120.6 | 106.6 |

The earlier eight-round sample showed SIMD128 switch time rising from
127.2 to 139.5 µs and scalar falling from 214.6 to 180.7 µs. The longer
run shows a slower scalar switch and near-equal SIMD128 medians. Both
variants won only 17 of 40 paired switch rounds. Individual frame p95
reached 1.71 ms. These noisy samples do not establish a general speedup.
Scalar grew 453 bytes and SIMD128 grew 451 bytes. Each revision matched
scalar vs SIMD128 final low 32-bit framebuffer hashes in every measured
round. Switch, slider, progress and theme changed pixels between revisions.
No per-frame allocation was observed by the WASM counter.

Run `taskset -c 2 node benchmarks/components.mjs --controls old-scalar.wasm old-simd128.wasm new-scalar.wasm new-simd128.wasm`.
Omit --controls for the full eight-round suite.
[Focused run](reports/benchmarks/redraw-controls.json) ·
[All scenes with GSAP](reports/benchmarks/redraw-gsap.json) ·
[All scenes without GSAP](reports/benchmarks/redraw-plain.json).

Run `python3 scripts/check_widget_pixels.py` against the generated site.
[Idle browser pixels](reports/benchmarks/control-pixels.json) and
[native output](reports/benchmarks/control-contrast.txt) measure opaque
interiors. Dark fill vs rail improved from 2.23 to 3.27 and off-switch
thumb vs track from 2.94 to 6.42. Light fill vs rail dropped from 4.50
to 3.17 to raise empty rail vs elevated surface from 1.25 to 3.16.
The minimum tested contrast against either default surface was 3.158.
This checks sampled boundaries, not full WCAG conformance.

## Historical component redraws

Published 8e01541 vs agent-enabled 1f6dd88, in microseconds per WASM redraw (lower is better). Scenes changed visually. Each number is the median of eight round medians with alternating order, four warmups and 16 timed pointer redraws per round. One AMD EPYC 9V74 thread, Node 24.22.3, 760 × 320, GSAP enabled. Timing covers gpui_web_step and excludes browser presentation. All new scalar and SIMD128 final hashes matched. The font and UI changes increased the respective raw modules from 203,646 to 261,145 and 211,918 to 269,011 bytes.

|Component|Old scalar|Old SIMD128|New scalar|New SIMD128|
|---|---:|---:|---:|---:|
|button|211|148|192|123|
|checkbox|217|131|156|103|
|switch|247|138|190|130|
|slider|218|148|238|210|
|progress|176|122|141|102|
|badge|286|210|220|168|
|tabs|200|140|144|107|
|accordion|248|165|185|130|
|dialog|3087|1538|981|884|
|toast|282|211|191|101|
|virtual-list|660|449|467|429|
|data-table|383|249|455|366|
|code-editor|403|323|330|257|
|dock|289|226|400|332|
|layout|395|262|324|228|
|text-engine|291|188|365|214|
|reactive|225|177|255|200|
|theme|231|168|276|214|
|accessibility|232|160|251|192|
|gsap-adapter|223|152|202|139|

Run `node benchmarks/components.mjs old-scalar.wasm old-simd128.wasm new-scalar.wasm new-simd128.wasm` with the published modules. [Samples, p95 and hashes](reports/benchmarks/components.json)

## Historical WebAssembly dashboard trace (29e9860)

Compared with d30580f on one AMD EPYC 9V74 CPU thread using Clang 19.1.7 (-O3) and Node.js 24.22.3. Twelve alternating pairs after two warm-ups. Both modules passed the self-test. All 40 samples of sidebar width, opacity and bar height matched, as did the final framebuffer hash. Timing includes dashboard initialization and the final hash.

| Variant | Baseline | Updated | Speedup |
|---|---:|---:|---:|
| scalar | 334.94 ms | 255.71 ms | 1.31× |
| simd128 | 158.37 ms | 107.26 ms | 1.48× |

Build the web-scalar-gsap and web-simd128-gsap presets on both revisions. Import compareTrace from benchmarks/wasm_trace.mjs and pass matching baseline and updated WebAssembly.Module objects. [Samples and module hashes](reports/benchmarks/wasm-trace.json)


## Native reference kernels

[All eight rounds](reports/benchmarks/cloud-reference.txt) ran on one logical AMD EPYC 9V74 CPU. Values are medians of the eight printed medians, in microseconds. C and Rust alternated running first. These results compare implementations of common tasks, including different caching, synchronization and data structures. No Zed binary was measured.

| Workload | GPUI-C µs | Rust µs | Rust / C | C wins |
|---|---:|---:|---:|---:|
| Arena · 10K raw | 8.480 | 9.110 | 1.07× | 8/8 |
| Arena · 10K zeroed | 9.945 | 13.195 | 1.33× | 8/8 |
| Entities · 10K | 245.440 | 333.375 | 1.36× | 7/8 |
| UTF-8 · 1 MB | 12.835 | 20.820 | 1.62× | 8/8 |
| Blend · 1080p | 369.620 | 725.405 | 1.96× | 8/8 |
| Hit test · 100K | 19.465 | 218.500 | 11.23× | 8/8 |
| Resize · 100K leaves | 3.165 | 512.475 | 161.92× | 8/8 |
| Edit one leaf · 100K | 3.780 | 512.125 | 135.48× | 8/8 |
| Scroll · 1M rows | 0.570 | 0.850 | 1.49× | 8/8 |
| Update height · 1M | 0.165 | 127.365 | 771.91× | 8/8 |

- Both compilers target the host CPU at level 3. GCC 14.2 uses loop unrolling and rustc 1.101 uses fat LTO. The portable build can give different rankings.
- Both arena workloads reset and allocate 10,000 blocks of 64 bytes aligned to eight bytes. The raw row uses Rust MaybeUninit. The initialized row writes zeros. C uses gpui_arena_alloc_fast. Separate ABI and 16-byte alignment results remain in the log.
- Entity churn uses inline storage in C and boxed, locked storage in Rust. SIMD rows use AVX-512 in C and the standard library or compiler-optimized slice loops in Rust.
- The legacy FULL label refers to a viewport resize alternating between 1920 and 1921 pixels after warm-up. The fixed-size child cache lets C skip unchanged subtrees. The Rust reference always walks the tree, including after a one-leaf edit. Neither row measures cold layout.
- Scrolling compares the visible range with overscan against two prefix-array searches. Height updates compare 500 Fenwick changes with 60 flat prefix updates, reporting time per change.

```sh
cmake --preset release-native
cmake --build build/release-native --parallel
NATIVE=1 RUNS=8 OUT=reports/benchmarks/cloud-reference.txt taskset -c 2 bash benchmarks/compare_gpui_rust/run_compare.sh
python3 scripts/native_reference.py
```

Use an available CPU number. The report summarizer expects the AVX-512 rows from this machine.

## Historical measurements

Earlier benchmark reports include the following files.
- `reports/benchmarks/baseline_before.txt` (pre-optimization baseline)
- `reports/benchmarks/after_optimization.txt` (post-optimization measurements)
- `reports/benchmarks/compiler_matrix.txt` (8-preset compiler/linker/PGO matrix)
- `reports/benchmarks/cachegrind_before.log` & `reports/benchmarks/cachegrind_after.log`
- `reports/benchmarks/asm_avx512_blend.txt` (AVX-512 kernel disassembly)

## 1. Environment & Methodology
- **Hardware**: Intel(R) Xeon(R) CPU @ 2.00GHz (4 vCPUs, AVX2/FMA/AVX-512F/BW/VL), Linux x86_64 (Ubuntu 24.04).
- **Compilers**: GCC 13.3.0 (`-std=c2x`), Clang 18.1.3 (`-std=c23`).
- **Methodology**: Every benchmark performs explicit warm-up iterations before timed sampling, uses `CLOCK_MONOTONIC` (`gpui_time_now_ns`), inserts compiler-opaque `bench_do_not_optimize_*` barriers to prevent dead-code elimination, runs on an idle system, and reports `min`, `median`, `mean ± 95% CI`, `P90`, `P95`, `P99`, `P99.9`, and `max`.

## 2. Core Subsystem Benchmarks (GCC 13 `-O3 -DNDEBUG`, Post-Optimization)

| Benchmark | Samples | Min (µs) | Median (µs) | Mean ± CI95 (µs) | P90 (µs) | P95 (µs) | P99 (µs) | P99.9 (µs) | Max (µs) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Allocator: `glibc malloc/free 10K*64B` | 200 | 248.66 | 258.00 | 269.74 ± 4.22 | 291.99 | 307.65 | 381.34 | 468.82 | 473.23 |
| Allocator: `GPUI Arena 10K*64B+reset` | 200 | 48.19 | **48.20** | 50.86 ± 1.16 | 53.33 | 70.14 | 84.31 | 107.65 | 112.60 |
| Allocator: `GPUI Slab 10K*64B+free` | 200 | 107.70 | **107.82** | 114.21 ± 2.68 | 129.73 | 132.60 | 184.73 | 282.15 | 285.20 |
| SIMD Blend 1080p `[Scalar]` | 100 | 6396.21 | 6459.13 | 6487.56 ± 22.48 | 6509.63 | 6741.53 | 7007.65 | 7023.92 | 7025.73 |
| SIMD Blend 1080p `[SSE4.2]` | 100 | 1143.18 | 1167.18 | 1188.44 ± 11.75 | 1231.60 | 1276.76 | 1477.51 | 1525.08 | 1530.37 |
| SIMD Blend 1080p `[AVX2]` | 100 | 568.68 | 628.62 | 634.22 ± 10.79 | 677.02 | 702.18 | 858.40 | 894.00 | 897.96 |
| SIMD Blend 1080p `[AVX512]` | 100 | 451.93 | **491.69** | 485.22 ± 4.61 | 510.51 | 516.55 | 524.06 | 553.51 | 556.78 |
| SIMD HitTest 100K `[Scalar]` | 100 | 81.92 | 85.59 | 89.54 ± 2.03 | 111.05 | 115.14 | 126.76 | 129.74 | 130.07 |
| SIMD HitTest 100K `[SSE4.2]` | 100 | 69.62 | **72.85** | 76.54 ± 2.06 | 82.73 | 103.58 | 120.37 | 121.23 | 121.32 |
| SIMD HitTest 100K `[AVX2]` | 100 | 59.74 | **64.28** | 74.59 ± 3.72 | 99.48 | 107.14 | 137.41 | 164.46 | 167.46 |
| SIMD HitTest 100K `[AVX512]` | 100 | 58.54 | **62.97** | 66.08 ± 2.00 | 69.96 | 88.43 | 110.91 | 126.03 | 127.70 |
| SIMD UTF-8 1MB `[Scalar]` | 100 | 585.03 | 619.17 | 624.81 ± 11.69 | 657.95 | 665.91 | 806.38 | 1082.15 | 1112.79 |
| SIMD UTF-8 1MB `[SSE4.2]` | 100 | 50.38 | 50.80 | 53.95 ± 1.91 | 57.49 | 82.18 | 95.06 | 102.44 | 103.26 |
| SIMD UTF-8 1MB `[AVX2]` | 100 | 28.05 | 28.81 | 42.65 ± 4.30 | 82.99 | 84.63 | 103.10 | 106.22 | 106.57 |
| SIMD UTF-8 1MB `[AVX512]` | 100 | 20.78 | **21.09** | 22.00 ± 0.89 | 21.88 | 22.96 | 50.87 | 53.80 | 54.13 |
| Layout FULL 1K nodes | 100 | 13.63 | 13.68 | 14.50 ± 0.77 | 13.75 | 17.34 | 38.34 | 40.40 | 40.63 |
| Layout INCR 1-node 1K | 100 | 0.96 | **0.97** | 0.97 ± 0.00 | 0.97 | 0.97 | 0.99 | 1.03 | 1.04 |
| Layout FULL 10K nodes | 100 | 134.71 | 136.75 | 143.62 ± 2.87 | 166.72 | 170.29 | 194.47 | 212.46 | 214.46 |
| Layout INCR 1-node 10K | 100 | 2.04 | **2.07** | 2.35 ± 0.55 | 2.08 | 2.08 | 2.73 | 27.45 | 30.20 |
| Layout FULL 100K nodes | 100 | 1499.69 | **1575.87** | 1592.44 ± 13.35 | 1659.10 | 1759.83 | 1815.21 | 1826.54 | 1827.79 |
| Layout INCR 1-node 100K | 100 | 10.48 | **10.57** | 10.88 ± 0.45 | 10.62 | 10.63 | 17.13 | 30.85 | 32.37 |
| Text: 1M-line PieceTable ins+del | 200 | 0.08 | **0.08** | 14.80 ± 28.69 | 0.10 | 0.14 | 3.04 | 2346.89 | 2927.48 |
| Text: HarfBuzz shape (HIT) | 200 | 0.11 | **0.12** | 0.12 ± 0.01 | 0.12 | 0.17 | 0.25 | 0.56 | 0.59 |
| Text: HarfBuzz shape (MISS) | 200 | 5.66 | 5.97 | 7.69 ± 0.56 | 8.56 | 12.26 | 26.12 | 40.47 | 42.39 |
| Render 1080p 1K quads (FULL) | 60 | 1737.91 | **2004.70** | 2022.03 ± 39.57 | 2221.25 | 2296.80 | 2379.29 | 2429.83 | 2435.44 |
| Render 1080p 1K quads (DIRTY 128²) | 60 | 77.70 | **77.90** | 81.29 ± 2.38 | 85.44 | 101.68 | 115.48 | 128.43 | 129.87 |
| Render 1080p 10K quads (FULL) | 60 | 11923.99 | **12187.78** | 12284.91 ± 126.36 | 12562.67 | 12654.02 | 13969.32 | 15654.03 | 15841.23 |
| Render 4K 1K quads (DIRTY 128²) | 60 | 78.77 | **79.05** | 82.11 ± 2.22 | 84.00 | 110.97 | 115.98 | 118.70 | 119.00 |
| VirtualList: 1M var-height scroll | 500 | 0.41 | **0.83** | 0.85 ± 0.02 | 1.09 | 1.22 | 1.36 | 1.51 | 1.51 |
| VirtualList: 1M height update | 500 | 0.06 | **0.16** | 0.20 ± 0.04 | 0.23 | 0.33 | 0.52 | 5.53 | 10.41 |

*Note on sample sizes*: `n = 60` for full-screen render benchmarks and `n = 100..500` for microbenchmarks; `P99.9` values at `n < 1000` represent interpolated upper-tail order statistics and should be interpreted as observed upper bounds rather than asymptotic `10^-3` quantiles.

## 3. Compiler, Linker & PGO Flag Matrix

PGO (`release-pgo-use`) was trained on realistic app workloads (`dashboard_app` + `stress_100k`) and evaluated on independent benchmark workloads (`bench_layout`, `bench_renderer`).

| Preset | Flags Summary | `libgpui_c.a` Size | Layout FULL 100K (med µs) | Layout INCR 100K (med µs) | Render 1080p 1K FULL (med µs) | Render 1080p 1K DIRTY (med µs) | Render 4K 1K DIRTY (med µs) |
|---|---|---:|---:|---:|---:|---:|---:|
| `release-o2` | GCC `-O2` | 262 KB | 1828.09 | 19.51 | 2194.28 | 88.59 | 91.55 |
| `release` | GCC `-O3` | 313 KB | 1634.17 | 10.53 | **1886.03** | 82.11 | 79.13 |
| `release-os` | GCC `-Os` | **240 KB** | 2018.44 | 11.84 | 2056.24 | 101.82 | 103.76 |
| `release-lto` | GCC `-O3 -flto` | 858 KB (LTO IR) | 1716.72 | 10.72 | 1915.53 | 80.78 | 81.43 |
| `release-native` | GCC `-O3 -march=native` | 299 KB | 1738.00 | 10.77 | 1995.58 | **63.85** | **65.43** |
| `release-hardened` | GCC `-O3 -flto -fstack-protector-strong -D_FORTIFY_SOURCE=3 -fcf-protection=full -Wl,-z,relro,-z,now` | 858 KB | 1624.31 | **10.52** | 2359.51 | 80.78 | 81.52 |
| `clang-release` | Clang 18 `-O3 -flto=thin` | 348 KB | 2315.91 | 14.78 | 1888.34 | 88.64 | 92.35 |
| `release-pgo-use` | GCC `-O3 -flto -fprofile-use` | 831 KB | **1613.83** | 10.73 | 2109.63 | 71.22 | 73.04 |

**Key Takeaways**:
- **`release-hardened`** incurs **<1% overhead** on 100K layout and dirty-rect rendering, and +25% on full-screen software rasterization (still meeting the 360 Hz 2.78 ms target at 2.36 ms).
- **`release-pgo-use` (PGO + LTO)** achieves the fastest 100K layout (`1613.83 µs`) and cuts dirty-rect render time by **13.3%** vs. `-O3` (`71.22 µs` vs `82.11 µs`) on independent test workloads.
- **`release-native`** reduces dirty-rect render latency to **63.85 µs** by enabling native AVX-512/BMI2 codegen across non-SIMD translation units too.
- **`release-os`** shrinks `libgpui_c.a` by **23.3%** (`240 KB` vs `313 KB`) while staying under 2.06 ms on 1080p full redraw.

## HTML application shell (#16)

Run `taskset -c 2,3 python3 scripts/bench_app_shell.py` on Linux with
Playwright and system Chromium. [Raw samples](reports/benchmarks/app-shell.json)
cover Chromium 156.0.8078.79 on AMD EPYC 9V74 in a shared environment.
After two warmup blocks, 20 blocks of 50 switches cycled three destinations,
changed slot text and forced layout in a 1360 × 900 viewport. Block means
ranged from 270 to 1,050 µs per switch. Median 353 µs, nearest-rank p95
542 µs. A preliminary unpinned run alongside the gallery suite had a wider
range (388–1,868 µs). The harness excludes deferred observers, user input
and presentation. This is a baseline for HTML, not a native renderer comparison.

Body descendant element counts were 1 before mounting, 23 during use and 1
after 100 mount/select/destroy cycles. This cannot detect detached heap
retention. Additional JS and CSS total 8,347 bytes raw or 3,054 bytes
when individually gzipped at level 9. Including the shared kit stylesheet
and agent module, the standalone source group totals 16,961 raw bytes.

## Workspace preferences (#17)

Run `taskset -c 2,3 python3 scripts/bench_settings.py` on Linux with
Playwright and system Chromium. [Samples and file sizes](reports/benchmarks/settings.json)
were collected on a shared AMD EPYC 9V74, Chromium 156.0.8078.79,
1360 × 900. Each cycle edits the name, dispatches input, forces layout,
clicks Discard and forces layout again. Two warmup blocks preceded 20
blocks of 50 cycles. Block means ranged from 814 to 1,588 µs, with median
1,071 µs and nearest-rank p95 1,418 µs per cycle. These times exclude
deferred observers, save callbacks and display presentation.

There was one body descendant before mounting, 26 while mounted and one
after 100 additional mount/edit/discard/destroy cycles. Detached nodes
and heap retention were not measured. The settings module and stylesheet
total 9,436 bytes raw and 3,244 individually gzipped at level 9. With
shared dependencies the source group totals 26,201 raw bytes.

## Team invitation editor (#18)

Run `taskset -c 2,3 python3 scripts/bench_invitations.py`. The
[raw samples](reports/benchmarks/invitations.json) cover headless
Chromium 156.0.8078.79 at 1360 × 900 on a shared AMD EPYC 9V74.
Starting with ten blank rows, remove row six, append one and force layout
after each action. Each cycle checks the original surviving nodes, three
controls per row and their agent IDs. Includes these checks and focus
changes, excludes typing, deferred observer work and presentation.

After two warmup blocks, 20 blocks of 50 cycles had block means of
2.704–4.758 ms per cycle. Median 4.056 ms and nearest-rank p95 4.750 ms.
No equivalent full rebuild preserves the original controls, so this
baseline does not imply a speedup over rebuilding. Counts of attached
body descendants were 1 before mount, 122 at ten rows and 1 after
100 remounts. Detached objects and heap were not measured.

The invitations module and CSS total 9,766 raw bytes or 3,157 bytes
individually gzipped at level 9. With shared files the group totals
26,660 raw bytes. Earlier #16 and #17 sizes describe the releases at
measurement time. Shared agent.js and the shell icon set have changed.

## Native tail removal

Build the release library and run
`taskset -c 2 python3 scripts/bench_agent_truncate.py` on Linux.
[Raw trials and summary](reports/benchmarks/agent-truncate.json).
GCC 14.2, C23, -O3 -DNDEBUG, one AMD EPYC 9V74 thread on a shared host.
Eight rounds rotate four fresh process modes and reverse the second half.
Each mode occupies each order position twice. Each process uses the
million-label workload above, including six pairs of unchanged and
1,000-update frames, then removes 10,000 IDs. These are headless 1000 ×
1000 software frames without per-node drawing, discovery or device I/O.
The full-record lookup pass after each frame can warm caches. Verification
includes retained IDs, positions, values, changed indices, removal order,
missing lookups and the revision and delta on the next unchanged patch.

| Prior frames and deletion | p50 / p95 ms | Minor faults | Peak KiB before → after | Next patch ms |
|---|---:|---:|---:|---:|
| Full, re-emit prefix | 151.0175 / 233.273 | 20 | 280820 → 280948 | 1.246 |
| Sparse, re-emit prefix | 241.2905 / 579.457 | 29965 | 159850 → 279658 | 1.335 |
| Sparse, truncate suffix | 0.7145 / 2.484 | 20 | 159888 → 160004 | 0.522 |
| Sparse, middle removal via full emission | 248.4420 / 400.325 | 30442 | 159908 → 281636 | 1.292 |

P95 is the maximum of eight samples by nearest rank. Other columns are
medians. The median of the eight paired rebuild/truncate ratios after
sparse updates was 331×. The median times themselves have a different
ratio. This applies only to deleting the tail with an unchanged prefix.
The middle control deletes indices 500,000 through 509,999 and moves
490,000 surviving records. No measured frame incurred a major page fault.
Peak RSS is the process high-water mark from getrusage, not live bytes.

### Where time went

For sparse → full prefix emission the median paint callback took
206.09 ms and the rest of the frame 34.30 ms. For truncation the callback
only stages a count (0.00092 ms median). Commit runs outside paint
after successful presentation. The median outside-paint time was
0.714 ms. These medians are independent. The page fault difference
is consistent with touching the spare bank for the first time. It does
not isolate a time per fault.

A separate warmed, batched index-only calibration after frame measurements
clears and refills 990,000 keys without copying nodes. In the sparse →
rebuild processes the median clear took 0.282 ms and reinsertion 22.282 ms.
This is not a direct timing of the corresponding frame subroutines. The
first patch after full emission can still clear a populated spare index.
Use full emission for middle insertion. See #20 below for contiguous deletion. For appends, see
the native tail append benchmark below. Use viewport virtualization when the host only needs visible
rows. That changes the number of inspectable IDs and is not equivalent
to this full snapshot. Probe costs depend on collision patterns.

## Native tail append

[Raw trials and medians](reports/benchmarks/agent-append.json). Linux
x86-64, shared AMD EPYC 9V74, GCC 14.2 release (-O3 -DNDEBUG -std=c2x).
Build the Linux benchmark and pin the driver and children to one CPU.

```sh
cmake --preset release
cmake --build build/release --target bench_agent_append
taskset -c 2 python3 scripts/bench_agent_append.py
```

Each of eight rounds starts four fresh processes. Order rotates and
reverses so each mode occupies each position twice. Each process reserves
one million slots per bank, emits one million labels, changes 1,000 values,
truncates to 990,000, restores 10,000 rows and issues an empty patch.
Restored IDs either match the removed suffix or are entirely new.
After each frame, untimed checks verify every record, lookup, action mask,
revision and delta. These checks can warm the cache. The refill time
includes constructing the input and presenting a 1000 × 1000 headless
software frame. No per-label drawing, GPU or device latency is measured.

| IDs | Method | Refill p50 / p95 ms | Peak KiB before → after | Minor faults | Next patch ms |
|---|---|---:|---:|---:|---:|
| Reused | Full | 198.786 / 766.349 | 159926 → 280910 | 30254 | 1.161 |
| Reused | Append | 1.566 / 1.964 | 159920 → 160962 | 264 | 0.732 |
| Fresh | Full | 179.540 / 394.407 | 159864 → 280910 | 30254 | 1.259 |
| Fresh | Append | 1.816 / 3.594 | 159938 → 160962 | 264 | 0.533 |

Each row represents eight trials. Nearest-rank p95 is the maximum here.
Other columns show medians. Paired full/append time ratios had medians
of 123.82× for reused IDs and 97.52× for fresh IDs. Individual ratios
varied widely on this shared host. These are medians of ratios, distinct
from dividing the table medians. No major faults were observed.

Peak RSS is the process high-water mark immediately before and after
refill. Both modes include a 1,120,000-byte caller array. Full emission
touches its first 1,000 records during setup, while append writes the
whole array during refill. The two banks reserve the same virtual
capacity. Append avoids materializing the retained prefix again. Its
duplicate check temporarily uses the spare index and clears only the
bounded probe range. Costs depend on collision patterns. The result
does not cover growth beyond the reserve, arbitrary insertion, built-in
widgets, or discovering which records changed.

## Native ordered range removal

[Raw paired trials](reports/benchmarks/agent-range.json) for #20.
Linux AMD EPYC 9V74, one logical CPU, GCC 14.2, C23 release, -O3
-DNDEBUG. Run from a Ninja release build with benchmarks enabled.

```sh
taskset -c 2 python3 scripts/bench_agent_range.py > reports/benchmarks/agent-range.json
```

Each pair removes 10,000 consecutive custom labels from one million
after identical sparse updates and lookups. Start positions are 0,
500,000, 989,000 and 990,000. Alternate process order and rotate
positions across eight rounds. Full emission and range removal both
validate every remaining record, lookup and delta outside the timer.
Empty results and zero-length intervals are correctness cases in
test_agent. Only nonempty removals of 10,000 are timed.

| Start | Method | p50 / p95 ms | Minor faults | Peak KiB before → after | Next patch ms |
|---|---|---:|---:|---:|---:|
| front | rebuild | 290.1445 / 580.543 | 30931 | 159858 → 283628 | 1.306 |
| front | range | 46.3595 / 60.993 | 20 | 159828 → 159924 | 0.625 |
| middle | rebuild | 293.4035 / 656.146 | 30442 | 159894 → 281622 | 1.054 |
| middle | range | 40.0965 / 45.135 | 20 | 159900 → 159922 | 0.519 |
| near | rebuild | 224.9090 / 540.863 | 29965 | 159860 → 279668 | 1.210 |
| near | range | 0.9385 / 3.174 | 20 | 159886 → 159952 | 0.653 |
| tail | rebuild | 262.4885 / 392.233 | 29965 | 159866 → 279674 | 1.409 |
| tail | range | 0.8670 / 2.022 | 20 | 159880 → 159924 | 0.695 |

Median paired full/range ratios are 6.86×, 7.43×, 253.42× and 302.00×
respectively. The tail case shares the implementation of truncate.
Large ratios reflect avoiding a full second bank after sparse edits.
Peak RSS is the process high-water mark through the structural frame,
before the next patch and map calibration. It does not measure released
capacity. Faults are per-frame deltas. Median major faults were zero.
Nearest-rank p95 is the maximum with eight samples. Other columns show
medians. The wide full-frame spread limits extrapolation.

With 490,000 shifted records even the faster middle case exceeds a
16.7 ms frame budget. The 1000×1000 software frame excludes per-row
drawing, layout and device transport. Use viewport virtualization if
only visible IDs matter. Re-emit after a layout change or reparenting.

## Gallery startup stability

[Raw coordinates](reports/benchmarks/gallery-startup.json) compare
8982392 with #21 using the same local Linux Chromium 156.0.8078.79
probe. Open the sign-in link, hold the WASM response, enter synthetic
text, center the recovery button and record its position. Then load or
abort WASM and activate the original coordinates. See TESTING.md for
the measure-only mode. Smooth scrolling and scroll anchoring are disabled.
Ordinary Chromium anchoring masked the movement in exploratory checks.

| CSS width | Input | Shift on success before → after (CSS px) |
|---:|---|---:|
| 320 | Emulated touch | 837.1 → 0 |
| 390 | Emulated touch | 866.8 → 0 |
| 768 | Mouse | 746.2 → 0 |
| 1360 | Mouse | 706.2 → 0 |

One check per theme, width and outcome per build, 16 checks each. Both
themes agreed. With the renderer above the forms all eight successful
loads moved the target away from the original coordinates. Placing the
playground after the HTML examples kept all eight usable. All eight
aborted loads were stable on both builds. This is a deterministic
geometry check, not a latency distribution or a field CLS measurement.

## Text scaling and keyboard reachability

[Raw geometry](reports/benchmarks/account-scale.json) compares dafcdfb
with #22 on Linux Chromium 156.0.8078.79. The same script checks 320,
390 and 1360 CSS px widths, 360 and 820 heights, both themes and root
fonts of 16 and 32px. Run scripts/check_account_scale.py as described
in TESTING.md. Each of the 24 configurations checks 19 focus positions
across login and recovery, including retries, back navigation and both
Tab directions. Hidden entries record step, part, free space below the
toolbar and space to the bottom of the viewport. Negative space counts
as partial or complete obstruction. Positions can repeat during a flow.

| Check | dafcdfb | #22 |
|---|---:|---:|
| Obstructed positions out of 456 | 74 | 0 |
| Input text / height, 16px root | 16 / 44 | 16 / 44 |
| Input text / height, 32px root | 16 / 44 | 32 / 53 |
| Error text, 32px root | 13 | 26 |

The candidate also passed 16 repeated and cross-mode jump checks.
These are layout observations at reduced motion. They do not measure
latency, browser zoom, OS font preferences or physical IME behavior.

## Synchronous visibility publication

[Raw samples](reports/benchmarks/account-visibility.json) for #23.
Run `python3 scripts/bench_account_visibility.py` on a generated site.
Linux Chromium 156.0.8078.79, 1360×900 CSS px. The same empty login
form and observers run both paths. A test-only binding override replaces
the targeted refresh with a full form refresh. Both paths must expose
the new pressed state and matching input type immediately. The earlier
deferred implementation fails that requirement and is excluded.

| Refresh scope | Median µs/toggle | p95 µs/toggle |
|---|---:|---:|
| Reveal button | 124.00 | 162.50 |
| Whole form | 167.25 | 227.00 |

Alternate order for four warm-up pairs and 20 measured pairs. Each
sample averages 200 programmatic clicks with an immediate state check
and microtask yield after each. The nearest-rank p95 is over block
averages. This measures event and metadata work without physical input,
display presentation, host callbacks or network time.

## Native HTML reset publication

[Raw trials](reports/benchmarks/form-reset.json) for #24. Run
`python3 scripts/bench_form_reset.py` on the generated site. Linux
Chromium 156.0.8078.79, one hidden host, 12 text fields, zero or 1,000
unrelated inputs. Four warm-up pairs, 30 measured pairs, alternating
order. Each trial starts with filled fields and matching metadata.
Verify restored defaults, filled flags and stable IDs after delivery.
For the reference, a test-only capture listener replaces the targeted
handler with a deferred refresh of the entire host, retaining native
defaults. Both paths schedule the same subsequent observation timer.

| Siblings | Refresh | Dispatch p50 ms | Through timer p50 / p95 ms |
|---:|---|---:|---:|
| 0 | Affected controls | 0.20 | 8.30 / 20.90 |
| 0 | Whole host | 0.10 | 8.50 / 20.30 |
| 1,000 | Affected controls | 0.10 | 7.15 / 15.10 |
| 1,000 | Whole host | 0.10 | 14.35 / 23.30 |

Through-timer measurements include synchronous dispatch, native reset,
publication and scheduler delay. Nearest-rank p95 for the small form
was slightly higher with targeted refresh. Timer variability and clock
resolution limit interpretation of small differences. These timings
exclude visible layout and display delivery. The shared agent module
grew from 4,241 to 6,395 bytes uncompressed. The standalone account
group grew from 26,895 to 29,926 bytes including shared modules.

## Account input events

[Raw samples and module hashes](reports/benchmarks/account-edit.json).
At db20389 run `python3 scripts/bench_account_edit.py` with cfcaed0 in local Git
history and the reviewed kit lock. The script compares that account.js
with the working module and rejects changes in shared agent.js and
shell.js. Separate shadow roots isolate the two module ID counters.
Chromium 156.0.8078.79 on Linux ran three fresh processes. Each rotates
the four cases and alternates baseline and candidate within each pair.
Four warm-up pairs precede 20 measured pairs per case per process.
The summaries pool 60 block means per version and case.

| Email edit | Before p50 / p95 µs | After p50 / p95 µs | Mutations before → after |
|---|---:|---:|---:|
| Login, idle | 135.5 / 395.0 | 30.0 / 67.0 | 4 → 0 |
| Login, invalid | 127.0 / 286.0 | 27.0 / 62.0 | 4 → 0 |
| Recovery, idle | 96.0 / 308.0 | 23.5 / 67.0 | 4 → 0 |
| Recovery, invalid | 100.5 / 253.0 | 28.5 / 136.0 | 4 → 0 |

Each block alternates two nonempty synthetic email strings for 100
input events. Invalid cases retain the same mismatch message after an
invalid submit. Include value assignment, event creation, synchronous
state checks and a microtask yield. Count DOM mutation records separately
on one matching edit per process. The input value property itself still
changes. Real transitions such as filling an empty field or correcting
an error still require updates. Hidden fixtures exclude browser layout,
paint, real typing and callbacks. Nearest-rank p95 is over block means.
Scheduling variability was high in exploratory runs. No heap profiling
was performed. The benchmark checks empty hosts after teardown.
Account module size grew by 789 bytes, from 8,913 to 9,702 uncompressed,
including the pending-focus change outside this timed path.

## Project browser · #26

Run `python3 scripts/bench_projects.py > reports/benchmarks/projects.json`.
[Samples](reports/benchmarks/projects.json) include nearest-rank p95, module
sizes and element counts. Linux x86-64, AMD EPYC 9V74, four CPU quota,
Chromium 156 headless, 1360 × 900, two warmups and 20 measured iterations
per size. Median milliseconds including synchronous layout, excluding module
loading, input generation, deferred observers and display presentation.

| Cards | Mount | Narrow to last | Restore all | Pin last | Body elements |
|---:|---:|---:|---:|---:|---:|
| 12 | 6.50 | 1.20 | 2.95 | 2.00 | 121 |
| 120 | 35.05 | 5.65 | 22.40 | 9.35 | 985 |
| 1000 | 213.35 | 169.45 | 161.40 | 76.00 | 8025 |

Filtering hides nodes. Attached body elements return to one host on teardown.
This does not measure retained JS heap. The complete standalone group costs
22,727 raw bytes including shared styles and agent bindings. The previous
static example had no equivalent interactions. Large portfolios need a
bounded rendering strategy before use in latency-sensitive applications.

## Optional project paging · #27

Run `python3 scripts/bench_project_pages.py > reports/benchmarks/project-pages.json`.
[Samples, p95 and counts](reports/benchmarks/project-pages.json). Linux x86-64,
AMD EPYC 9V74, four CPU quota. Chromium 156 headless at 1360 × 900, grid.
Two warmups then 20 trials per mode, alternating mode order. Same build,
same synthetic projects. Search finds the last project, clearing restores
the first page, pin moves the twelfth visible project to the front.
The earlier #26 test pinned the last record and used a different build.
These medians in milliseconds include forced layout and exclude module
loading, data generation, deferred observers and presentation.

| Records | Page size | Mount | Search | Clear | Pin | Next | Previous |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 12 | All | 6.35 | 0.95 | 2.40 | 1.75 | — | — |
| 12 | 12 | 6.00 | 1.05 | 3.80 | 2.05 | — | — |
| 120 | All | 42.80 | 6.20 | 31.80 | 3.45 | — | — |
| 120 | 12 | 8.10 | 2.30 | 5.65 | 2.65 | 5.45 | 5.45 |
| 1000 | All | 225.10 | 154.15 | 177.05 | 5.80 | — | — |
| 1000 | 12 | 5.30 | 1.20 | 2.70 | 2.05 | 4.20 | 3.45 |

At 1,000 records the DOM starts with 128 body descendants instead of
8,025 and stays within 128 throughout a separate 84-page traversal.
Both modes returned to one attached host on destroy. Heap was not measured.
Paging defers off-page rendering and retains the dataset. Navigation p95
reached 16.8 ms for Next. A 12-record list already fits one page, where
recreating cards after a search increased median clear time. Keep the full
grid for small sets. The module grew from 11,830 to 15,209 raw bytes
excluding shared dependencies. Headless timing varies with host load.

## Direct project navigation · #28 and #29

Run `python3 scripts/bench_project_jump.py > reports/benchmarks/project-jump.json`.
[Raw samples](reports/benchmarks/project-jump.json). Linux x86-64,
AMD EPYC 9V74, four CPU quota. Headless Chromium 156, 1360 × 900,
1,000 local records, 12 per page. Alternate order for 20 pairs after
two warmup pairs. Each trial starts with a fresh mount and a separate
Next / Previous round trip. Force layout after every operation.
Times below are median / nearest-rank p95 in milliseconds.

| Path | Operations | Mount | Next | Previous | Page 1 to 84 |
|---|---:|---:|---:|---:|---:|
| Next | 83 clicks | 6.05 / 12.30 | 4.10 / 8.80 | 3.35 / 8.70 | 398.45 / 586.90 |
| Jump | 1 edit + 1 click | 6.05 / 17.10 | 3.15 / 19.60 | 3.70 / 14.60 | 2.15 / 5.10 |

The direct route skips rendering 82 intermediate pages. It sets the
whole field once, dispatches input and clicks Go. Both routes verify
the last four keys and focus on the first Open button, before and after
microtasks. Excludes setup, asynchronous observers, presentation and
human input. Both routes run the same build. Timing variation on the
identical setup steps illustrates noise. The earlier #27 build mounted
128 body descendants, now 141. The last page has 77, teardown leaves one.
This does not measure heap. Combined projects.js and projects.css grew
from 15,209 to 19,925 bytes including host reset support. The standalone
group with shared styles and agent module totals 30,822 bytes.

## Task board · #30

Run `python3 scripts/bench_tasks.py > reports/benchmarks/tasks.json`.
[Final samples and p95](reports/benchmarks/tasks.json) · [Earlier threshold](reports/benchmarks/tasks-early.json).
Linux x86-64, AMD EPYC 9V74, four CPU quota, headless Chromium 156,
1360 × 900. Two warmups and 20 trials per mode, alternating order for
paired sizes. Equal columns. Edit the last Done card with one input event
and save. Move that card to To do, delete it and undo. Median milliseconds
include forced layout, exclude imports, data generation, deferred observers,
human typing and display. The three static rows offered no comparable actions.

| Tasks | Layout | Mount | Edit | Move | Delete | Undo |
|---:|---|---:|---:|---:|---:|---:|
| 9 | Shipped | 7.95 | 12.90 | 2.40 | 1.05 | 1.95 |
| 90 | Shipped | 48.10 | 89.30 | 7.80 | 3.05 | 4.65 |
| 90 | Early deferral | 16.15 | 117.15 | 81.45 | 3.10 | 3.60 |
| 360 | Shipped | 41.25 | 41.55 | 5.35 | 2.55 | 2.55 |
| 360 | Always render | 110.85 | 190.00 | 4.70 | 2.05 | 2.75 |
| 900 | Shipped | 96.75 | 115.30 | 12.00 | 6.50 | 5.85 |
| 900 | Always render | 329.95 | 574.95 | 13.00 | 4.35 | 6.25 |

For columns above 96 cards, content-visibility auto defers layout offscreen.
90 tasks showed a faster mount with early deferral but a much slower move.
At 900, edits became cheaper while median deletion rose by 2.15 ms.
Tail times vary substantially, including a 110.2 ms edit p95 at nine tasks.
The full board lock and focus changes still cost time. All 8,142 body
descendants at 900 remain attached until deletion or teardown. One host
remains after destroy. No heap measurement. The module costs 15,720 raw
bytes, or 26,617 with shared CSS and agent bindings.

### Optional task board paging (#31)

Run scripts/bench_task_pages.py. [Raw samples](reports/benchmarks/task-pages.json)
include 12 paired runs after two warmups on Linux, headless Chromium 156,
1360 × 900, EPYC 9V74, four CPU quota. Both modes use the same build.
Medians in milliseconds on 900 tasks evenly distributed across three lanes:

| Operation | All cards | Six per lane |
|---|---:|---:|
| Mount | 140.80 | 10.50 |
| Edit | 148.70 | 17.55 |
| Move | 10.05 | 3.05 |
| Delete | 6.30 | 3.45 |
| Undo | 4.90 | 2.35 |

The sequence edits the first visible To do task and moves it to Doing
before deletion and undo. Layout is forced. Browser presentation and heap
usage are unmeasured. Mounted elements fell from 8,142 to 228 while all
records remained in memory. Traversal checks covered 50 pages per balanced
lane and 150 pages in one lane. The skewed 900-task mount took 139.2 vs
5.1 ms. Small boards can regress. At nine tasks mount went from 7.4 to
13.3 ms and at 90 tasks delete went from 2.45 to 6.65 ms. Outliers include
a 360-task edit p95 around 779 ms. Keep paging opt-in and repeat on devices
before choosing a default. No comparison with native GPUI is implied.

### UI Kit finder (#35)

Run scripts/bench_kit_finder.py after generating _site/ui. In Linux
Chromium 156 at 1360 × 900, eight links, 30 measured blocks of 50 queries
after three warmups, the median block average was 1.231 ms per query
and nearest-rank p95 was 3.644 ms. The cycle covers title and category
matches, no matches and restoring all links. Includes input dispatch,
forced layout and a microtask yield. This excludes presentation and
physical keyboard latency. An earlier run with concurrent tests measured
0.691 ms median. Host variability limits comparisons.
[Recorded blocks](reports/benchmarks/kit-finder.json).

### Changing invitation roles (#36)

Run scripts/bench_invitation_roles.py with f647e7a available locally.
[Chromium 156 results](reports/benchmarks/invitation-roles.json) compare
the old invitations module against the new one with identical support
files. Each hidden form starts with empty, invalid emails. Toggle the
first role, dispatch input and change, and read the published role index.
After four warmup blocks, alternate order for 24 paired blocks of 50.
Median block averages in microseconds per change:

| Recipients | Before | After |
|---:|---:|---:|
| 1 | 40 | 40 |
| 10 | 43 | 36 |
| 100 | 56 | 35 |
| 500 | 166 | 35 |

This isolates event handling and excludes rendering and observer delivery.
The run shared a host with browser tests. Address changes while invalid
and submission still validate the entire list.

### Account submission with cancellation support (#37)

At 57745bf run scripts/bench_account_submit.py with 7bb4287 available locally.
[Raw observations](reports/benchmarks/account-submit.json) cover three
Chromium 156 launches. Each alternates 24 paired blocks of 25 submissions
after four warmups. Median block averages rose from 616 to 632 µs for
login and from 432 to 446 µs for recovery. The account module grew from
9,702 to 10,469 bytes. A single-launch pilot measured 694 to 768 µs
and 446 to 424 µs respectively. Browser tests shared this host, so the
small differences may reflect run variation.

The hidden forms use synthetic values and an immediately resolved promise.
Includes successful validation, callback dispatch, agent state verification,
microtask yields and input clearing. This does not measure cancellation
latency, presentation, keyboard interaction or external authentication.

### Shared agent refresh (#38)

Run scripts/bench_account_submit.py with 57745bf available locally, then
repeat with --visible. The harness loads each version of account.js with
its matching agent.js. Both keep cancellation and use identical shell.js.
Three Chromium 156 launches per workload alternate 24 paired blocks after
four warmups, with 25 successful submissions per block. Medians of the
72 block averages are in microseconds. Buttons and inputs were separately
instrumented to count getAttribute("aria-busy") reads on a hidden form.

| Action | Hidden before → after | Forced layout before → after | Reads before → after |
|---|---:|---:|---:|
| Sign in | 616 → 448 | 2286 → 2102 | 34 → 10 |
| Recovery | 368 → 288 | 1962 → 1826 | 20 → 6 |

The forced variant loads styles in separate shadow roots and reads form
height while pending and after completion at 1280 × 900. Both variants
include synthetic values, resolved callbacks, observer delivery and agent
checks. Neither includes screen presentation or network access. Browser
tests shared the machine. Earlier hidden pilots varied considerably in
absolute times. Compare only paired columns. Consuming records alone
left 22 and 13 reads respectively in a separate diagnostic run.
[Hidden samples](reports/benchmarks/agent-refresh.json) and
[forced layout samples](reports/benchmarks/agent-refresh-visible.json)
include module hashes.

### Paged notification inbox (#39)

Run scripts/bench_inbox.py. [Raw samples](reports/benchmarks/inbox.json)
include hashes for all four files. Linux Chromium 156, 1360 × 900, 760 px
host and ten items per page. Each of 15 rounds after three warmups mounts
a fresh local snapshot, marks the first item read, selects Unread and
marks all read. Medians in milliseconds include forced layout after
each step. Timing excludes data generation, deferred observers, display
and network. The machine also ran browser tests.

| Items | Descendants after mount | Mount | Toggle | Filter | Mark all read |
|---:|---:|---:|---:|---:|---:|
| 10 | 113 | 4.9 | 0.9 | 3.2 | 1.1 |
| 1,000 | 113 | 5.4 | 0.7 | 4.1 | 1.2 |
| 100,000 | 113 | 49.1 | 0.7 | 10.2 | 1.1 |

The live DOM depends on page size. Source data, normalized records,
order and unread membership still consume memory proportional to item
count. Filtering scans the snapshot. Removing the first unread entry
can shift the remaining filtered array. No heap or native timing claim.

### Unread page cursors (#40)

Run scripts/bench_inbox_cursor.py with b6b926b in local git. See
[paired samples](reports/benchmarks/inbox-cursor.json) for all module hashes.
Linux Chromium 156, 1360 × 900, 760 px host, ten notifications per page.
Three launches rotate the case order. Each runs three warmup pairs then
16 alternating pairs. The same input and support files are used in each
pair. Mark the first row read, filter unread, mark the first filtered
row read, then mark all read. Unlike #39, this includes filtered removal.
The table shows pooled median milliseconds for each operation. Includes
forced layout and synchronous focus. Excludes input generation, checks,
observer delivery, teardown and presentation.

| Items | Initially unread | Mount | Toggle | Filter | Filtered removal | Mark all |
|---:|---:|---:|---:|---:|---:|---:|
| 10 | 7 | 5.220 → 4.518 | 0.780 → 0.678 | 3.088 → 2.563 | 2.770 → 2.780 | 1.298 → 1.720 |
| 1,000 | 667 | 4.065 → 3.538 | 0.573 → 0.585 | 3.108 → 3.088 | 4.135 → 3.380 | 1.270 → 1.108 |
| 100,000 | 66,667 | 45.425 → 29.013 | 0.540 → 0.553 | 10.003 → 2.298 | 2.933 → 2.763 | 1.220 → 1.118 |
| 100,000 | 20 | 25.660 → 24.383 | 0.505 → 0.493 | 5.433 → 2.630 | 2.833 → 2.928 | 0.908 → 1.025 |

At 100,000 records, filtering was faster in 47 of 48 regular pairs and
44 of 48 sparse pairs. Mount was faster in 35 and 29 respectively, with
a slower median in one launch for each pattern. At 1,000 items the filter
won only 16 pairs. Mark all was slower at ten items in each launch.
Do not extrapolate to small lists, heap usage, physical devices or arbitrary
sparsity. An earlier prototype measured a slower sparse mount. The final
version preallocates the ordered array and checks duplicate keys on insert.

## Inbox source (#41)

Run `python3 scripts/bench_inbox_source.py` for the [raw samples and module hashes](reports/benchmarks/inbox-source.json). Linux headless Chromium 156 at 1360 × 900, 760 px host, three warmups and 16 alternating rounds. Each trial mounts a fresh inbox and advances once. All notifications start unread. The immediate host generates ten rows per page, 20 in total. The final view has 114 descendant elements.

| Logical rows | Source mount ms | Local mount ms | Source Next ms | Local Next ms |
| ---: | ---: | ---: | ---: | ---: |
| 1,000 | 3.1375 | 3.7425 | 3.0375 | 2.9275 |
| 100,000 | 2.2275 | 29.6500 | 1.9800 | 1.6150 |
| 1,000,000 | 1.8175 | — | 1.7175 | — |

Medians include generation in the source, readiness checks and forced layout. Local input construction, teardown, network, storage and screen presentation are excluded. Small timing differences can reflect warmup and noise. Local Next was faster at both comparable sizes. The million-row case simulates the total and exercises only two pages. No full million-row load or heap size was measured.

## Agent refresh and Next (#42)

Run `python3 scripts/bench_inbox_binding.py` with 9cc0d9e available locally.
[Raw samples, paired differences and hashes](reports/benchmarks/inbox-binding.json).
Only agent.js varies. Two fresh Linux Chromium 156 sessions each used
eight warmup pairs and 40 alternating pairs per size. Values are medians
in milliseconds at 1360 × 900 with a 760 px host. Each refresh sample
averages 20 synchronous scans of the unchanged second page. Next measures
a programmatic click through readiness and layout with an immediate
100,000-item logical source. It excludes network and paint.

| Session | Rows | Refresh before | Refresh after | Next before | Next after |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 10 | 0.1141 | 0.0979 | 4.8750 | 4.7400 |
| 1 | 50 | 0.4269 | 0.3520 | 9.6125 | 10.5125 |
| 2 | 10 | 0.1205 | 0.0959 | 4.1725 | 3.6575 |
| 2 | 50 | 0.3937 | 0.3284 | 8.6400 | 8.7775 |

Refresh medians fell 14–20%. Next improved at ten rows and regressed at
fifty in both sessions. Small differences may include scheduling and GC.
Measure again on target devices before generalizing to user-visible latency.

## Long inbox layout (#43)

Run `python3 scripts/bench_inbox_layout.py` with commit 6bced84 available.
[Raw pairs, trace spans and hashes](reports/benchmarks/inbox-layout.json).
The #42 binding experiment can be reproduced in its 6bced84 checkout.
Chromium 156 on Linux used a 1360 × 900 viewport with a 760 px host,
100,000 logical unread messages and an immediate two-page provider.
Each series alternated versions for six warmup and 30 measured pairs in
separate tabs. Two browser sessions reversed the comparison order.

The separate instrumented baseline (24 trials after eight warmups) used
50 rows. Median main-thread layout took 9.748 ms, UpdateLayoutTree
0.039 ms, row creation and attachment 1.563 ms and agent refresh calls
0.821 ms. Median total was 14.001 ms. Spans may overlap. No complete
MinorGC or MajorGC event was recorded inside these intervals. This does
not exclude GC elsewhere or allocation costs.

| Rows | Session | Visible before → opt-in (ms) | All before → opt-in (ms) | Visible paired delta (ms) | Identical code paired delta (ms) |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 10 | 1 | 4.408 → 5.800 | 4.443 → 5.815 | +0.805 | +0.108 |
| 10 | 2 | 3.055 → 3.652 | 3.145 → 3.672 | +0.065 | −0.625 |
| 50 | 1 | 12.143 → 6.100 | 12.220 → 22.932 | −5.027 | −0.550 |
| 50 | 2 | 12.235 → 8.525 | 12.408 → 28.155 | −3.215 | +2.300 |

Times are medians from a programmatic Next at scroll origin through
button bounds up to the first offscreen row. All includes reading every
remaining button. Deltas are medians of paired differences. Normal layout
applies to the first ten. The ten-row test was slower and control noise
was substantial. Only the 50-row visible path improved in both sessions.
Forced full geometry became more expensive. Keep deferOffscreen off for
full scans or precise scroll heights. Focus restores normal layout.
This measures neither focused paging nor scrolling, paint or network.

## Targeted notification inspection (#44)

Run `python3 scripts/bench_inbox_inspect.py` for the
[paired samples and hashes](reports/benchmarks/inbox-inspect.json).
Two Chromium 156 sessions on Linux at 1360 × 900 used a 760 px host,
deferred layout, three warmup rounds and 18 measured rounds. Each method
rotates through the first, second and third position. Outputs are checked
against live DOM snapshots. State medians are microseconds per query for
blocks of 100 public IDs with 20 misses. The scan enumerates row buttons
before finding a match. Geometry medians are milliseconds for row four
on separate fresh mounts after a forced host layout. The all-row method
builds every snapshot before finding the requested one.

| Session | Rows | State inspect µs | Selector µs | Scan µs | Bounds inspect ms | Selector ms | All ms |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 10 | 2.275 | 1.600 | 5.050 | 0.0925 | 0.0575 | 0.1325 |
| 1 | 50 | 2.550 | 3.525 | 20.125 | 0.0775 | 0.0450 | 15.6375 |
| 2 | 10 | 2.975 | 2.825 | 7.000 | 0.0800 | 0.0500 | 0.1050 |
| 2 | 50 | 2.350 | 3.175 | 17.275 | 0.0850 | 0.0425 | 14.0450 |

The selector was faster for bounds and ten-row state. Inspection also
checks ownership, slot identity and modal availability. Full snapshots
force offscreen layout on long pages. The difference primarily reflects
how much data is requested. The fixture excludes mount, paint, transport,
colors, validation and scrolling. It does not measure arbitrary offscreen
targets or the memory cost of storing a row reference and slot per entry.

## Task and project inspection (#45)

Run `python3 scripts/bench_workspace_inspect.py` with 852a439 in Git history.
[Samples, platform and hashes](reports/benchmarks/workspace-inspect.json).
Two headless Linux Chromium 156 sessions used a 1360 × 900 viewport, a
760 px host and 10,000 local records with only the first page mounted.
All tasks start in one lane. Mount medians in ms include forced layout
and alternate the old and current modules. Lookup medians in µs per ID
use fresh state objects for task edit or project pin buttons. Each block
has 100 queries with 20 misses. Methods rotate through all positions.
Three warmups and 18 measured rounds per case. Results must match.
Fixture generation, paint, transport and teardown are excluded.

| Run | Cards | Module | Mount before | Mount after | Inspect | Selector | Enumerate and find |
| ---: | ---: | --- | ---: | ---: | ---: | ---: | ---: |
| 1 | 10 | Tasks | 13.100 | 19.460 | 4.175 | 2.850 | 12.975 |
| 1 | 100 | Tasks | 21.700 | 23.150 | 4.750 | 8.375 | 97.875 |
| 1 | 10 | Projects | 12.325 | 12.358 | 2.125 | 2.075 | 7.600 |
| 1 | 100 | Projects | 23.215 | 21.608 | 3.125 | 4.750 | 63.450 |
| 2 | 10 | Tasks | 10.333 | 11.678 | 2.700 | 2.975 | 8.300 |
| 2 | 100 | Tasks | 19.940 | 21.228 | 4.825 | 6.800 | 104.000 |
| 2 | 10 | Projects | 9.375 | 11.123 | 1.800 | 1.775 | 7.700 |
| 2 | 100 | Projects | 18.555 | 19.655 | 2.550 | 4.575 | 56.075 |

At 100 cards, inspection beat exact selectors and full enumeration in
both sessions. Ten-card selector comparisons were mixed. The DOM methods
do less ownership and modal validation. State lookup excludes geometry
and color reads. Task mounts took longer in all four cases. These results
do not isolate setup costs or measure retained memory. See issue #46.

## Task setup and heap (#46)

Run `python3 scripts/bench_task_setup.py` with both pinned commits in Git
history. [Raw measurements](reports/benchmarks/task-setup.json) and
[initial #45 reproduction](reports/benchmarks/task-setup-repro.json).
Two Linux Chromium 156 sessions, 1360 × 900 viewport, 760 px host and all
records in To do. Each case rotates four versions for four warmups and
20 timed rounds. The second browser reverses order. Old is 852a439.
Base and control are separate copies of 60f23b7. After uses one pass over
inputs and no second set of all initial keys. Median milliseconds include
validation, mounting and forced layout. Inputs were already constructed.
Imports, paint, teardown, inspection and network are excluded.

| Session | Tasks / page size | Key prefix | Old | Base | Control | After |
| ---: | --- | --- | ---: | ---: | ---: | ---: |
| 1 | 10,000 / 10 | k | 9.293 | 9.400 | 10.265 | 7.940 |
| 2 | 10,000 / 10 | k | 9.890 | 9.465 | 9.485 | 7.863 |
| 1 | 10,000 / 100 | k | 25.007 | 21.805 | 19.402 | 22.300 |
| 2 | 10,000 / 100 | k | 16.975 | 16.600 | 17.943 | 17.012 |
| 1 | 10,000 / 10 | local- | 13.363 | 11.493 | 12.090 | 10.245 |
| 2 | 10,000 / 10 | local- | 10.425 | 11.293 | 10.285 | 9.450 |
| 1 | 100 / all | k | 11.345 | 11.675 | 12.173 | 10.945 |
| 2 | 100 / all | k | 15.242 | 16.245 | 14.490 | 15.643 |
| 1 | 100,000 / 10 | k | 64.680 | 52.475 | 61.068 | 36.383 |
| 2 | 100,000 / 10 | k | 90.327 | 90.112 | 85.830 | 63.508 |

At 100,000 tasks the median paired change was −23.38 and −22.74 ms
versus +5.42 and −7.77 ms for identical code. At 10,000 / 100 the
medians rose by 0.50 and 0.41 ms and paired changes had opposite signs.
The original #45 regression cannot reliably be attributed to inspection.

A separate instrumented baseline at 10,000 / 10 used six warmups and 24
trials. Median validation and map construction took 4.083 ms, copying
the key set 1.135 ms, grouping 0.465 ms, shell construction 0.520 ms,
cards and attachment 0.913 ms, binding 0.540 ms and the layout interval
4.390 ms. Five samples included a minor GC event and one a major GC
event. Trace event timings can overlap the marked phases.

With 100,000 inputs and ten cards, median incremental V8 heap after forced
GC fell from 8,013,864 to 6,703,256 bytes and from 8,040,016 to 6,727,088
bytes. Four alternating measurements per version per session subtract
the prebuilt fixture heap. Native DOM memory, process peaks and first-add
latency on dense local-N keys were not measured.

## First task after import (#47)

Run `python3 scripts/bench_task_add.py` with 7e5f9ad in Git history.
[Raw samples, hashes and post-GC memory](reports/benchmarks/task-add.json).
Linux Chromium 156, 1360 × 900 viewport, 760 px host, ten cards per lane.
Each session rotates baseline, an identical module and the candidate for
three warmups and 12 measured rounds. Session two reverses this order.
Each trial mounts prebuilt inputs into To do, adds twice to In progress,
deletes and restores the first new card, then adds again. All IDs and
focus targets are checked. Deleted cases also delete the first two
imported IDs before adding. Times in ms include simulated Add, title entry,
Save and forced layout. Combined is the median of each trial's mount plus
first addition, excluding any intervening deletions. No paint, typing delay,
transport, fixture generation or teardown.

| Imported IDs | Run | First before | First control | First after | Combined before | Combined after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 100k consecutive | 1 | 48.91 | 63.43 | 16.21 | 94.20 | 54.31 |
| 100k consecutive | 2 | 63.95 | 64.10 | 19.35 | 92.10 | 51.95 |
| 100k with deletions | 1 | 82.65 | 73.69 | 20.49 | 128.37 | 67.08 |
| 100k with deletions | 2 | 63.66 | 53.25 | 13.97 | 93.31 | 46.06 |
| 10k consecutive | 1 | 13.27 | 15.79 | 13.92 | 20.58 | 25.98 |
| 10k consecutive | 2 | 17.86 | 16.93 | 14.46 | 30.05 | 25.15 |

At 100k consecutive keys, mount medians rose from 36.63 to 40.68 ms
and 27.44 to 35.23 ms. First addition fell 67–70%. Second and post-undo
results varied. Sparse (even), leading-zero, ordinary and 10k cases did
not show consistent benefits. See all runs on the public performance page.
The final design builds the index only after 32 collisions. An eager
prototype added setup work even for sparse inputs.

Four alternating measurements per session at 100k dense inputs measured
incremental post-GC V8 usedSize of 4,727,332 → 4,704,220 and
4,715,484 → 4,715,248 bytes. These small differences do not establish a
heap improvement. Measurements are at mount, before index creation.
The bitset itself needs 12,500 bytes for 100k entries, released when the
cursor passes its range. Peak process memory and active-index heap were
not measured.

## Inspecting settings and invitation controls (#48)

Run `python3 scripts/bench_form_inspect.py` from the project root.
[Samples and hashes](reports/benchmarks/form-inspect.json) cover Chromium
156 on Linux at 1360 × 900, two fresh launches. Each method gets three
warmup and 18 measured blocks of 1,000 queries. Rotate method order, cycle
through live controls, miss every fifth ID and compare all results outside
timing. The DOM alternatives use the same snapshot reader, trust the
intact DOM for ownership and reuse the known phase. Times below are
medians of block averages in microseconds per ID, in launch order.

| Form | Indexed inspect | Exact CSS selector | Materialized scan |
| --- | ---: | ---: | ---: |
| Settings | 3.70 / 3.63 | 5.36 / 4.37 | 9.38 / 7.35 |
| Invitations, 1 | 2.56 / 2.39 | 2.91 / 3.07 | 5.10 / 5.53 |
| Invitations, 10 | 5.73 / 3.53 | 7.88 / 5.91 | 23.35 / 18.68 |
| Invitations, 100 | 6.63 / 4.81 | 15.15 / 12.69 | 154.37 / 123.08 |

The index holds three extra entries per live recipient. At 100 recipients
the selector took 2.28–2.63 times as long. Small-form differences vary
between launches. These idle reads exclude setup, mutation, memory cost,
optional bounds and colors, painting, native rendering and network work.

## Account control lookup (#49)

Run `python3 scripts/bench_form_inspect.py --account`. The
[account samples](reports/benchmarks/account-inspect.json) use the #48
method with empty fields and two new Chromium 156 launches. The login
view has five controls and recovery has three. Both DOM baselines parse
phase before timing and trust the intact fixture. The component checks
the current layout, form, native owner and control path on each hit.
Each cell lists median microseconds per ID in launch order.

| View | inspect | CSS selector | Materialized scan |
| --- | ---: | ---: | ---: |
| Login | 4.39 / 6.68 | 4.95 / 6.73 | 8.20 / 13.26 |
| Recovery | 3.37 / 2.83 | 3.82 / 3.17 | 6.00 / 4.47 |

The second login pair differs by about 0.05 µs. Launch variation is
larger than this difference. Prefer inspection for ownership checks and
predictable output. No general selector speedup is established. These
idle measurements exclude construction of the per-view map, submission,
callback work, layout, rendering and all native targets.

## Invitation row mutations (#50)

Run `python3 scripts/bench_invitation_rows.py` with 2b7c805 available.
[Raw samples and SHA-256 hashes](reports/benchmarks/invitation-rows.json)
compare that commit with the complete-row insertion and backward numbering
changes. Two fresh Chromium 156 launches use separate hidden shadow roots
for the variants. Each block removes a row then appends one, 12 times,
alternating version order across three warmups and 18 timed blocks.
Times include synthetic clicks and a microtask checkpoint. Checks for
retired IDs, new controls and labels run outside the timer.

Median microseconds per operation at 500 rows, in launch order.

| Removed | Remove before | Remove after | Add before | Add after |
| --- | ---: | ---: | ---: | ---: |
| First | 2163.3 / 1708.3 | 1774.2 / 1332.7 | 1173.8 / 1128.8 | 972.3 / 798.3 |
| Penultimate | 665.2 / 837.1 | 422.9 / 566.0 | 649.6 / 735.6 | 634.8 / 707.9 |

Removing the penultimate entry took 36% and 32% less time. A first
removal still changes every remaining label. Removal at 10 rows varied
in both directions. Compare within pairs. These measurements combine
changes and exclude invalid-list validation, CSS, layout, paint and
user input latency. See the performance page for all eight cases.

## Invalid invitation edits (#51)

Run `python3 scripts/bench_invitation_edits.py` with 087324e available.
[Source hashes and samples](reports/benchmarks/invitation-edits.json)
cover two Chromium 156 launches. Forms live in separate hidden shadow
roots. The last row stays blank while the first alternates between a
unique address and either malformed text or a case variant of row two.
Three warmup blocks precede 18 measured blocks per variant with alternating
order. Each block includes 24 input events and four repeat previews with
microtask checkpoints. Checks outside timing verify field and form state.

Median microseconds per operation at 500 rows, in launch order.

| Scenario | Edit before | Edit after | Preview before | Preview after |
| --- | ---: | ---: | ---: | ---: |
| Malformed | 579.1 / 857.8 | 31.9 / 47.3 | 3140.6 / 5054.4 | 3224.4 / 4549.4 |
| Duplicate | 706.2 / 746.7 | 54.3 / 49.9 | 4498.8 / 4091.9 | 4560.0 / 4015.0 |

Paired 500-row edit ratios ranged from 13.01 to 18.17. Every preview
still scans all rows and builds new groups. At 10 rows one duplicate
edit pair regressed from 50.5 to 53.7 µs and all four preview pairs
were slower, including 483.1 to 881.9 µs for malformed input. The
measurements combine DOM, observer and validation costs. They exclude
construction, paint, layout and network work. Index storage scales with
live rows. Edits can scan and shift both affected groups, so costs for
many copies of the same address may differ.

## Unchanged invalid invitation preview (#52)

Run `python3 scripts/bench_invitation_edits.py --preview` with d05847c
available. [Samples and hashes](reports/benchmarks/invitation-preview.json)
cover two Chromium 156 launches, separate hidden shadow roots, three
warmups and 18 paired blocks with alternating version order. Each block
runs 24 cycles at ten rows or six cycles at 500. The last address is
blank. Other addresses are distinct or identical. Each cycle times a
repeat preview and then the first edit to a fresh address in row one.
Restoration and checks for duplicate ownership fall outside timing.

Median microseconds per operation at 500 rows, in launch order.

| Group | Preview before | Preview after | First edit before | First edit after |
| --- | ---: | ---: | ---: | ---: |
| Distinct | 3326.7 / 4112.5 | 1972.9 / 2922.9 | 92.9 / 141.7 | 62.9 / 156.7 |
| Identical | 4953.7 / 3482.5 | 2724.2 / 2465.8 | 272.9 / 212.9 | 239.2 / 203.8 |

500-row retries took 29–45% less time. First edits varied. At ten rows,
three preview pairs improved 6–11% and one regressed 8.9% (425.6 to
463.3 µs). No consistent small-form gain. These measurements cover
synthetic events and microtask checkpoints. They exclude initial setup,
changed drafts between previews, style, paint and device input latency.
The measurements combine direct field path checks and duplicate index
reuse. They do not isolate a single cause.

## Visible invitation preview (#53)

Run `python3 scripts/bench_invitation_visible.py` with d00982a available.
[Raw timings and fixture hashes](reports/benchmarks/invitation-visible.json)
use Chromium 156 in two launches at 390 × 900 and 1360 × 900 CSS pixels.
Each variant uses its own shadow root with the shipped styles. Only the
timed form is visible. After three warmup pairs, 18 pairs alternate order.
First means a submission from editing with a blank last field on an
already mounted editor. Late means a silent replacement of that field by
a case variant of the first address on retry. Each starts with Preview
focused. The test verifies the new error, focus and viewport intersection.

Median milliseconds per operation at 250 rows. Focus is a nested call,
included in the corresponding total. See the raw report for ten rows
and first-preview focus times.

| Run | Width | First before → after | Late before → after | Late focus before → after |
| --- | ---: | ---: | ---: | ---: |
| 1 | 390 | 3.462 → 3.832 | 2.668 → 2.545 | 1.212 → 1.255 |
| 1 | 1360 | 3.993 → 4.025 | 3.535 → 3.200 | 1.700 → 1.495 |
| 2 | 390 | 3.715 → 3.910 | 3.375 → 2.805 | 1.715 → 1.462 |
| 2 | 1360 | 4.250 → 4.498 | 4.110 → 3.680 | 1.885 → 1.725 |

Late retry medians improved 4.6–16.9% at 250 rows. First previews were
0.032–0.370 ms slower. At ten rows the late result ranged from 4% faster
to 21% slower. These measurements include forced layout and a microtask
checkpoint. They exclude mounting, physical input, paint and screen
presentation. A separate regression test counts reads of unchanged
prefix controls. The timing report does not measure errors() enumeration.

## Finding published field errors (#54)

Run `python3 scripts/bench_form_errors.py` for the
[raw samples and source hashes](reports/benchmarks/form-errors.json).
Both paths must return identical ordered control IDs. Bulk reads project
IDs from errors() and individual reads filter a precomputed list through
inspect(). The latter does not need to discover controls or compute error
codes. Each fixture submits once with the last indicated fields blank.
Two Chromium 156 launches at 1360 × 900 use three warmups and 18 measured
paired blocks, alternating order. Each block contains max(12, floor(600
divided by field count)) reads. Times exclude setup, validation, rendering
and result comparison. Median microseconds per list in launch order.

| Form | Errors / fields | Bulk | Individual |
| --- | ---: | ---: | ---: |
| Settings | 1 / 1 | 8.80 / 5.55 | 8.25 / 5.14 |
| Login | 2 / 2 | 16.97 / 9.23 | 16.36 / 7.26 |
| Recovery | 1 / 1 | 8.29 / 3.65 | 8.53 / 3.64 |
| Invitations | 1 / 10 | 5.96 / 5.38 | 59.25 / 53.79 |
| Invitations | 1 / 250 | 4.79 / 5.42 | 1002.92 / 1161.04 |
| Invitations | 250 / 250 | 1104.58 / 1066.25 | 1224.58 / 858.33 |

Bulk enumeration still walks all invitation entries but skips availability
checks for valid fields. The sparse invitation result is specific to that
workload. Small and all-invalid forms showed no consistent speed benefit.
Use inspect for a known field and errors for ordered reasons.

## Portable agent registry (#55)

At f177b10 run `python3 scripts/bench_kit_registry.py` for the [size report](reports/benchmarks/kit-registry.json).
The script exports a fresh source tree, removes only the agents section
for comparison, and encodes both JSON documents with identical formatting
and file hashes. Version 1 covers nine groups and ten views.

| Format | UTF-8 bytes | gzip level 9 bytes |
| --- | ---: | ---: |
| Files and groups | 4511 | 2035 |
| With agent declarations | 8559 | 2616 |
| Additional bytes | 4048 | 581 |

These are local serialized sizes. Gzip uses zero modification time.
There is no network or execution speed claim. The full source archive
includes the registry and checksum manifest. The nine individual examples
exclude registry.json. Component code does not fetch it at runtime.

## Platform registry (#56)

At 401f534 run `python3 scripts/bench_kit_registry.py` and compare the output with
[the original platform registry report](https://github.com/olgunozoktas/gpui-c/blob/401f534/reports/benchmarks/platform-registry.json).
All three variants use the same reviewed source hashes for this revision.

| Format | UTF-8 bytes | gzip -9 bytes |
| --- | ---: | ---: |
| Files and groups | 4511 | 2035 |
| With portable methods and fields | 8559 | 2615 |
| With gallery, WASM and native discovery | 43155 | 6111 |

The 3496 additional compressed bytes describe 74 gallery examples, 20
WASM scenes and 22 native entries. The sets overlap. This measures local
storage only. Each of the nine example archives still excludes the index.

## Native X11 agent transitions (#57)

Linux x86_64, GCC release-gsap, GPUI software renderer, 180 × 240 window
on a private 1024 × 768 × 24 Xvfb server. Three fresh processes run eight
warmups and 100 alternating checked states each. Each transition starts
before querying the allowed actions. The first timestamp follows frame
submission and XFlush. The second follows property checks, local pixel
verification and matching XGetImage readback on a separate connection.
The color must alternate so a stale frame cannot pass the next sample.

| Endpoint | Pooled median (µs) | Nearest-rank p95 (µs) |
| --- | ---: | ---: |
| Frame submitted | 291.0 | 1650.1 |
| Server pixel observed | 377.4 | 1891.8 |

Both rows include the same starting work. XGetImage polling and host
scheduling contribute to the tail. This is a baseline for this fixture.
Physical input, compositor scanout, GPU performance and comparisons with
Zed require separate measurements. [Raw nanoseconds](reports/benchmarks/agent-x11.json).

With Xlib development files, Xvfb, xvfb-run and xauth on PATH at configure
time, run the following from the prepared repository.

```sh
cmake --preset release-gsap
cmake --build --preset release-gsap --target test_agent_x11 test_agent_controls
ctest --test-dir build/release-gsap -R 'test_agent_(x11|controls)' --output-on-failure
python3 scripts/bench_agent_x11.py
```

## Ordinary checkbox input after modal isolation (#58)

Eight pairs alternate which binary runs first on CPUs 2 and 3. Each process
runs the #57 X11 fixture. The timed section is identical, with no dialog
visible. Each row pools 800 measured transitions. Both endpoints start at
the mask query. Times in microseconds use a nearest-rank p95.

| Build | Submit median | Submit p95 | Observe median | Observe p95 |
| --- | ---: | ---: | ---: | ---: |
| 8125eeb | 190.7 | 977.4 | 259.8 | 1389.0 |
| Modal isolation | 186.4 | 1205.4 | 235.5 | 1853.0 |

Both medians fell while both p95s rose. The observed per-process medians
varied from 142 to 722 µs on the baseline and 159 to 1070 µs on the
candidate. Scheduling and server round trips limit inference. An earlier
unrestricted exploratory run before lookup reuse had a higher observed
median and lower p95 on the candidate. The changes do not demonstrate
a consistent speedup. These samples do not measure dialog animation.

Build test_agent_x11 with release-gsap in two prepared source trees. Use
a trusted local executable from 8125eeb as the baseline. From the current
tree run the following, adjusting CPU availability as needed.

```sh
taskset -c 2,3 python3 scripts/bench_agent_x11.py --baseline ../prior/build/release-gsap/test_agent_x11
python3 scripts/bench_kit_registry.py
```

[Paired samples](reports/benchmarks/agent-x11-modal.json) include binary
digests. The [registry](reports/benchmarks/platform-registry.json) now lists
18 native functions in 43196 bytes overall, or 6119 bytes at gzip level 9.
The new declaration adds 41 raw bytes and 8 compressed bytes over #56.

## Changed rows and X11 submission (#59)

The #58 experiment varied with scheduling. This experiment pins the client
to CPU 2 and its private Xvfb server to CPU 3. Both release-gsap executables
use the same test driver and linker instrumentation. Run order alternates
across 16 pairs, collected in two blocks of eight. Each process performs
8 warmups and 100 timed checkbox flips on a mapped 180 × 240 window.
Each row pools 1600 samples per build using the median and nearest-rank
p95 in microseconds. [Per-run samples and hashes](reports/benchmarks/x11-stages.json).

| Stage | 1f315bd median / p95 | Changed rows median / p95 |
| --- | ---: | ---: |
| Query to verified pixel | 245.9 / 746.8 | 172.5 / 336.3 |
| Query to submission | 197.5 / 674.1 | 150.4 / 240.8 |
| Renderer | 102.9 / 157.7 | 99.0 / 151.1 |
| XPutImage and XFlush | 44.6 / 526.0 | 12.5 / 41.3 |
| Submission thread CPU | 198.2 / 674.8 | 150.8 / 241.3 |
| Post-submit validation | 30.0 / 138.3 | 21.4 / 96.9 |
| Direct dense presentation | 73.2 / 433.7 | 78.4 / 534.5 |
| Direct identical presentation | 73.1 / 451.7 | 33.4 / 52.0 |

The new build had a lower observed median in all 16 pairs. Across all
flips the median fell 29.9% and p95 fell 55.0%. Each flip passed 12960
image bytes to Xlib, down from 172800. This excludes protocol framing.
The renderer and Xlib intervals lie inside submission. Thread CPU includes
clock sampling. Post-submit includes reading thread time, checking node
state and local pixels, then polling XGetImage on another connection.
Combine submission and post-submit per sample before taking quantiles.
Neither physical input nor hardware display latency is measured.

Two separate direct calls alternate a dense change with its repeat after
the widget loop. Their samples share the row index only, and measure
submission without the subsequent observer wait. Identical uploads fell
to zero. Fully changed frames still upload the entire image and were
7.1% slower at median and 23.3% slower at p95. Repeat traffic can affect
the next dense sample. Test continuous full-motion workloads separately.
Avoid comparisons to #58 timings collected with different CPU affinity.

### Reproduce the paired build

From a trusted checkout containing this benchmark, prepare the earlier
runtime with the same measurement code. This assumes Linux, a static
build, a linker supporting --wrap, Xlib development files, taskset,
xvfb-run, Xvfb and xauth. Use two available CPU numbers on other machines.

```sh
prior=$(mktemp -d)
git archive 1f315bd | tar -x -C "$prior"
cp --parents CMakeLists.txt benchmarks/x11_profile.h benchmarks/x11_calls.h benchmarks/bench_x11_motion.c tests/agent_x11.h "$prior"
for src in "$prior" "$PWD"; do
  (cd "$src" && GPUI_OFFLINE=1 bash scripts/prepare_deps.sh &&
    cmake --preset release-gsap &&
    cmake --build --preset release-gsap --target bench_x11_stages)
done
python3 scripts/bench_x11_stages.py "$prior/build/release-gsap/bench_x11_stages" --client 2 --server 3
```

## Continuous X11 frame submission (#60)

Use the same harness to compare the full image path (1f315bd), retained
row bands (9daba17) and the new vectorizable channel swap. Linux x86_64,
GCC 14.2 release-gsap, 24-bit Xvfb pinned to CPU 3 and the client to CPU 2.
Each of the six possible build orders runs twice. In each process the
smaller window runs first. Each size has eight warmups and a burst of 64
precomputed full images. Every pixel changes at every transition. Four
patterns rotate, with a fifth used for the final timed frame. No image
readback, repeated frame or printing interrupts the burst.

Values are pooled median / nearest-rank p95 in microseconds over 768 frames
per build and size. Preparation ends on entry to the first wrapped
XPutImage. It includes validation, boundary checks and channel conversion.
Xlib covers XPutImage and XFlush calls. Presentation includes both stages
and caller overhead. Quantiles are calculated separately, so do not add them.

| Window | Build | Preparation | Xlib | Presentation |
|---|---|---:|---:|---:|
| 180 × 240 | 1f315bd | 27.2 / 53.9 | 41.4 / 565.4 | 71.4 / 603.0 |
| 180 × 240 | 9daba17 | 27.4 / 48.4 | 42.0 / 772.7 | 71.0 / 837.5 |
| 180 × 240 | Vectorized rows | 13.3 / 25.3 | 37.1 / 381.5 | 51.6 / 433.6 |
| 800 × 450 | 1f315bd | 196.5 / 386.3 | 288.8 / 1064.0 | 506.0 / 1502.5 |
| 800 × 450 | 9daba17 | 202.8 / 481.5 | 307.7 / 1373.6 | 538.4 / 1625.4 |
| 800 × 450 | Vectorized rows | 106.7 / 249.4 | 261.9 / 856.3 | 374.8 / 1064.3 |

At each size the candidate had a lower presentation median in 11 of 12
rounds against 9daba17. Preparation medians fell 51.5% and 47.4%.
Xlib includes socket backpressure and host scheduling. The per-burst
drain is one sender XSync after all 64 frames. A second connection
checks every RGB pixel of all five preflight patterns and the final image.
Intermediate timed frames have no individual completion fence. These are
client costs, with no physical input, panel or GPU latency measurement.
[Raw samples, thread CPU, drain intervals and hashes](reports/benchmarks/x11-motion.json).

### Sparse updates and repeated frames

Re-ran the #59 harness on the two retained-image builds with 16 alternating
pairs. All 1600 flips per build sent 12960 image bytes each. All identical
frames sent zero. Values are median / p95 in microseconds.

| Metric | 9daba17 | Vectorized rows |
|---|---:|---:|
| Checkbox submission | 157.0 / 248.7 | 135.8 / 217.4 |
| Checkbox verified | 181.1 / 346.1 | 158.6 / 353.7 |
| Direct dense before repeat | 89.8 / 514.4 | 54.0 / 503.9 |
| Identical repeat | 33.7 / 51.2 | 15.6 / 16.9 |

The checkbox observation p95 rose 2.2% despite the lower submission p95.
The observer includes a separate X connection and property checks.
An exploratory run before expanding the color test showed the same
direction. [Paired control samples](reports/benchmarks/x11-motion-controls.json).

### Reproduce

Use the #59 prerequisites and trusted sources. Copy only the common
measurement harness and build definitions to both older checkouts.

```sh
set -e
full=$(mktemp -d)
rows=$(mktemp -d)
git archive 1f315bd | tar -x -C "$full"
git archive 9daba17 | tar -x -C "$rows"
for dir in "$full" "$rows"; do
  cp --parents CMakeLists.txt benchmarks/x11_calls.h benchmarks/x11_profile.h \
    benchmarks/bench_x11_motion.c tests/agent_x11.h "$dir"
done
for dir in "$full" "$rows" "$PWD"; do
  (cd "$dir" && GPUI_OFFLINE=1 bash scripts/prepare_deps.sh &&
    cmake --preset release-gsap &&
    cmake --build --preset release-gsap --target bench_x11_motion bench_x11_stages)
done
python3 scripts/bench_x11_motion.py "$full/build/release-gsap/bench_x11_motion" \
  "$rows/build/release-gsap/bench_x11_motion"
python3 scripts/bench_x11_stages.py "$rows/build/release-gsap/bench_x11_stages"
```

## Scoped focus and ordinary X11 input (#61)

The same ca5f5ad harness and scripts/bench_x11_stages.py ran against the
original library and the library with #61. To repeat, use two ca5f5ad trees,
copy only the five changed src files into the candidate, build Release
bench_x11_stages with GSAP and X11 in both and pass the baseline executable
to the candidate script. Keep the newer correctness tests out of both
timing fixtures. The baseline cannot satisfy their modal assertions.

16 alternating pairs on CPUs 3 (Xvfb) and 2 (client), 1,600 flips per build.
Median / p95 in µs from reports/benchmarks/agent-focus.json.

| Stage | ca5f5ad | #61 |
|---|---:|---:|
| Verified pixel | 174.0 / 778.1 | 171.3 / 615.2 |
| Submission | 139.6 / 439.2 | 139.1 / 338.6 |
| Thread CPU | 140.1 / 440.0 | 139.6 / 339.4 |
| Dense control | 64.3 / 525.8 | 56.7 / 565.6 |
| Identical control | 15.6 / 17.7 | 15.6 / 33.7 |

Median submission differed by under 1 µs. Both presentation controls had
worse tails. Large variance limits attribution. This ordinary checkbox
workload measures neither modal transitions nor physical display latency.

## Focus ring rebuild (#62)

Run python3 scripts/bench_focus_ring.py OLD/libgpui_c.a NEW/libgpui_c.a
using trusted GCC Release GSAP archives from e986077 and this change.
The driver links one C fixture twice, pins each process to CPU 0 on this
host and alternates the starting version across 20 pairs. After 256 warmup
frames it reverses registration order every frame, tracking the middle ID.
Each batch registers 2,097,152 IDs. Values are median / nearest-rank p95
of batch averages in thread CPU nanoseconds per rebuild and lookup.

| Stops | Frames per batch | Previous | Stable ID |
|---|---:|---:|---:|
| 16 | 131,072 | 46.1 / 66.2 | 50.3 / 76.6 |
| 64 | 32,768 | 161.6 / 200.1 | 179.4 / 278.5 |
| 256 | 8,192 | 697.6 / 1088.8 | 678.8 / 1069.2 |

The baseline retained zero targets. The new code retained all 3,440,640.
Small groups paid a median 4.2 and 17.8 ns respectively. The 256-stop
difference is small relative to variation. This measures CPU only and
excludes events and rendering. Samples in reports/benchmarks/focus-ring.json.

## WASM keyboard navigation (#63)

Run python3 scripts/bench_tab_keys.py against the generated _site.
Chromium 156.0.8078.79, cross-origin isolated loopback, reduced motion,
inspector closed. Each column is a separate viewport and binary. Each
includes 16 warmups and 96 synthetic arrow events, with one explicit
stepNow per arrow. Ctrl+ArrowRight uses 128 prebuilt events per batch.
Values in µs are median / nearest-rank p95 from reports/benchmarks/tab-keys.json.

| Operation | 1360 SIMD128 | 390 scalar |
|---|---:|---:|
| Arrow dispatch | 472.5 / 3225 | 492.5 / 1395 |
| Refresh after arrow | 777.5 / 5925 | 747.5 / 2635 |
| Ignored shortcut, batch mean | 2.89 / 7.77 | 3.28 / 7.70 |
| Eight arrows, one refresh | 2145 / 4635 | 2087.5 / 3260 |
| Eight arrows, eight forced refreshes | 9437.5 / 17730 | 9247.5 / 16440 |

For the last two rows, 24 paired bursts alternate order. Paints fell
from 192 to 24 per configuration. The forced control displays every
intermediate state. Batching presents only the last state in a synchronous
burst. All 448 idle checks including warmups produced zero paints. These
are main-thread tests. They do not measure physical input, screen reader
behavior or scanout. Width and binary vary together so this cannot isolate
the effect of SIMD.

## Accordion commands (#64)

Run python3 scripts/bench_accordion_keys.py --site PATH for each trusted
generated site. Baseline a40be8d ran first, then the candidate. Chromium
156.0.8078.79, inspector closed, 16 warmups, 96 synthetic click samples,
128 unchanged writes per batch and 24 paired bursts per mode. Median / p95
in µs. The before and after JSON files include all samples and paint counts.

| Operation | 1360 SIMD128 before | 1360 SIMD128 after | 390 scalar before | 390 scalar after |
|---|---:|---:|---:|---:|
| Click dispatch | 155 / 450 | 517.5 / 1225 | 150 / 420 | 567.5 / 2360 |
| Following refresh | 672.5 / 1590 | 805 / 1625 | 595 / 990 | 877.5 / 2335 |
| Unchanged write | 1.80 / 6.33 | 1.15 / 4.18 | 1.56 / 2.89 | 1.17 / 3.83 |
| Eight actions | 3765 / 6480 | 1987.5 / 3310 | 2420 / 10565 | 2015 / 3580 |
| Eight forced refreshes | 5957.5 / 7270 | 9392.5 / 12465 | 4030 / 6595 | 8035 / 10390 |

Ordinary bursts per configuration went from 192 synchronous paints plus
24 follow-ups to 24 synchronous paints and zero follow-ups. Forced runs
went from 360 plus 24 to 192 plus zero. Timings exclude later animation
callbacks. Click dispatch and forced refreshes regressed. Baseline buttons
were inside a closed inspector. The new controls participate in focus and
layout. These separate runs cannot isolate which work caused the change.
See #66 for a matched visible baseline. The tests exclude hardware latency.
Both new variants passed 112 idle checks each. Scalar grew by 558 bytes
and SIMD128 by 560. See reports/benchmarks/accordion-keys-before.json
and reports/benchmarks/accordion-keys.json.

## Dialog focus and rendering (#65)

Run python3 scripts/bench_dialog_keys.py against the generated site.
See reports/benchmarks/dialog-keys.json for Chromium version and samples.
Each row has 16 warmups, 96 measured pairs and 24 four-pair bursts.
Times below are medians in ms for separate dispatch and refresh calls.

|Viewport and WASM|Open dispatch|Open refresh|Cancel dispatch|Cancel refresh|Four pairs|
|---|---:|---:|---:|---:|---:|
|1360 SIMD128|0.065|4.933|0.058|3.565|29.725|
|390 scalar|0.070|4.558|0.065|3.538|25.295|

One synchronous paint updated focus per transition. No follow-up paints
or idle repaints across 248 probes per configuration. The previous demo
needed a second paint to expose Cancel and failed the focus check, so
there is no equivalent timing comparison. Burst p95 reached 119.355 ms
on the wider viewport and 41.365 ms on the narrower one. Investigate the
long tail before promising frame budgets. Use the isolated run after
other browser suites finished. Shared cloud scheduling remains variable.
These synthetic calls exclude display latency. Different widths prevent
isolating SIMD effects. Scalar and SIMD128 packages grew by 947 and
969 bytes respectively from the previous Pages build.

## Visible accordion (#66)

Use the Pages tree ff52e9e (source release e06e64a) in base/ and
the verified candidate in candidate/ under the same directory. Run
`python3 scripts/bench_accordion_visible.py DIRECTORY`. The earlier
visible implementation from #64 is included in this baseline with the
shared dialog changes from #65. Both inspectors were closed. Chromium
156.0.8078.79 ran A, B, B, A for each configuration. Each pass warms
up eight times per single-action path and records 24 more samples plus
12 bursts per mode. Raw observations are in
[accordion-visible.json](reports/benchmarks/accordion-visible.json).

Median / p95 in microseconds, pooled by build and width.

|Operation|1360 SIMD128 base|1360 candidate|390 scalar base|390 candidate|
|---|---:|---:|---:|---:|
|Mouse host sync|157.5 / 450|75 / 195|135 / 445|75 / 1065|
|Mouse handler through layout|1425 / 4255|1312.5 / 4315|1390 / 3335|1110 / 2925|
|Synthetic dispatch|597.5 / 2110|492.5 / 1140|430 / 1095|405 / 945|
|Synthetic through layout|2427.5 / 8020|1650 / 4050|1557.5 / 2860|1405 / 3305|
|Agent through layout|2302.5 / 6130|1877.5 / 6460|1655 / 4125|1657.5 / 3485|
|Eight actions|2202.5 / 7565|1960 / 3165|1860 / 3550|1942.5 / 3355|
|Eight forced refreshes|12190 / 23240|7915 / 16355|7200 / 72330|6855 / 14675|

Playwright mouse clicks record pointerdown to focus separately. Handler
timings start in onclick with focus already transferred. Synthetic click
and ID commands alternate between headers and include focus. Single
actions force one refresh and a geometry read. C frame, presentation,
accessibility and host samples are parts of the refresh. Burst times
exclude the final layout read. Each pass checks painted and DOM focus,
region visibility and typed agent state. Every configuration and build
had 24 burst paints, 192 forced paints, 32 paints during drain windows
and zero paints on 240 explicit idle probes. Follow-up attribution and
the 4.4% higher narrow burst median remain in #68. Mouse p95 increased
at 1360 and narrow synthetic p95 also rose. Headless browser timing on
a shared host cannot establish device latency or statistical significance.
The JS package grew by 132 bytes and the WASM binaries were unchanged.

## Dialog stage costs (#67)

Use the Pages tree 5dcf1c6 (release 2a469c9) in base/ and the verified
candidate in candidate/. Run `python3 scripts/bench_dialog_stages.py DIRECTORY`
without competing test jobs. Linux x86_64 6.18.64, Chromium 156.0.8078.79,
900 px viewport height and closed inspector. Each width and variant ran in
A, B, B, A order. Per pass, warm up eight pairs and sample 24 more, then
time 32 bursts of four pairs. The table pools both passes per build.
[Samples, host and per-pass p95](reports/benchmarks/dialog-stages.json).

Median / p95 in milliseconds. Open and Cancel include agent activation,
synchronous paint and a final layout read. Four pairs sum activation and
paint only. C drawing is part of Open. Timers on browser functions and
positioning add overhead. The first overlay DOM read through the final
style assignment includes geometry reads. The showModal call is inside
accessibility synchronization. Do not sum nested timings.

|Width|WASM|Build|C draw on open|Open|Cancel|Four pairs|
|---:|---|---|---:|---:|---:|---:|
|1360|simd128|base|1.1500 / 2.400|5.3775 / 10.435|3.6450 / 6.965|31.4325 / 51.285|
|1360|simd128|candidate|0.6475 / 1.395|4.6475 / 6.445|3.8975 / 6.910|29.0825 / 80.240|
|1360|scalar|base|1.3900 / 2.300|5.7475 / 9.550|4.3975 / 8.065|31.3975 / 53.965|
|1360|scalar|candidate|0.9000 / 1.685|4.9350 / 7.390|4.0550 / 10.645|25.3500 / 34.825|
|390|simd128|base|0.8825 / 2.345|4.7850 / 7.570|3.5025 / 7.445|23.5725 / 28.800|
|390|simd128|candidate|0.5000 / 1.645|5.1025 / 8.925|3.7625 / 9.035|25.9675 / 50.825|
|390|scalar|base|0.9000 / 1.360|4.7875 / 7.810|3.5100 / 5.720|28.2825 / 47.795|
|390|scalar|candidate|0.6250 / 1.845|4.4900 / 8.635|3.7925 / 9.305|23.9750 / 37.765|

Median C draw and overlay times dropped in all configurations. Both
scalar burst tails fell, while both SIMD128 tails rose. The narrow
SIMD128 open median and three Cancel medians also rose. Per-pass burst
p95 varied substantially. The earlier 119.355 ms observation in #65
used different instrumentation and sample counts. Treat this as a shared
host comparison. No claim of hardware latency or attribution to SIMD.
See #69 for independent isolation of renderer and browser costs.

Each pass painted 320 transitions once each with zero later paints and
zero repaints on 96 idle probes. The sampled C frame hashes agreed.
Running `python3 scripts/test_shadow_parity.py DIRECTORY` additionally
matched 168 complete framebuffers across the 20 browser components,
two themes, two widths, both variants and both dialog states.
Scalar and SIMD128 grew by 680 bytes each. The JS host grew by 385 bytes.

## Accordion pointer attribution (#68)

Place the Pages tree 8a7f58e (release c3fb490) under base/ and the
verified candidate under candidate/. From the Linux build workspace run
`python3 scripts/bench_accordion_visible.py DIRECTORY --trace`. The
[raw report](reports/benchmarks/accordion-events.json) includes the
event order, second header position, drain paints and framebuffer hashes.
Clang 19.1.7, AMD EPYC 9V74, Chromium 156.0.8078.79. Two fresh browsers
ran ABBA then BAAB, reversing the assignment of synthetic and agent
actions to the headers. Each pass records 24 samples per single path
after eight warmups and 12 bursts per mode. Four passes per width and
build give 480 drain windows including warmups.

Across each width all 64 baseline follow-up paints coincided with the
same 36 px header movement and a canvas pointerleave. The before and
after 32-bit hashes agreed. Each width had 32 such paints after
synthetic activation and 32 after ID activation. The candidate received
the same 64 leaves with zero extra paints. Mouse clicks, both burst
types and the extra 256 parked ID controls per build and width had zero
follow-ups. The 480 explicit idle probes per build and width were clean.

Median / p95 in microseconds. Singles include a layout read. Bursts
end after the synchronous refresh, before any later callback. The
pointer check does not run during an eight-action burst with no pointer
input. Keep scheduling noise and browser focus overhead separate from
the measured improvement in frame counts.

|Path|1360 SIMD128 base|1360 candidate|390 scalar base|390 candidate|
|---|---:|---:|---:|---:|
|Mouse|1292.5 / 3060|1230 / 3220|1137.5 / 2915|1117.5 / 2805|
|Synthetic|1717.5 / 4940|1610 / 4320|1477.5 / 2260|1720 / 4885|
|Agent|1672.5 / 6285|1650 / 4030|1447.5 / 2905|1560 / 4285|
|Eight actions|2060 / 3320|2315 / 6250|1867.5 / 5205|2207.5 / 4150|
|Eight forced refreshes|9542.5 / 17935|9732.5 / 25780|7920 / 12115|8140 / 12925|

Both burst medians rose. Narrow shared-refresh median rose 18.2%
while its p95 fell 20.3%. See #70 for timing isolation. Timers and
event probes add overhead. Width and binary vary together. This
headless run cannot establish mobile hardware latency. Each WASM
variant grew 74 bytes and the JS host was unchanged.

## Dialog host and renderer isolation (#69)

Run these commands in a full checkout with the Pages history, verified
candidate in _site and a fresh directory outside the repository.

```sh
python3 scripts/prepare_dialog_matrix.py "$DIRECTORY"
cp -a _site "$DIRECTORY/candidate"
python3 scripts/bench_dialog_matrix.py "$DIRECTORY" > "$DIRECTORY/raw.json"
python3 scripts/analyze_dialog_matrix.py "$DIRECTORY/raw.json" > reports/benchmarks/dialog-matrix.json
python3 scripts/test_shadow_parity.py "$DIRECTORY"
```

The local fixtures pair the ae9646b and 671be4b hosts with the original
and optimized shadow WASM from Pages 5dcf1c6 and 8a7f58e. The first bit
in h0r0 names the host and the second names the renderer. Each pair
uses the checked binaries and source loader, with fresh manifest pins
and SRI. The independent release comparison uses da6e8c3 from Pages
eb67ede and the current candidate with identical WASM.

Eight fresh headless Chromium sessions run SIMD128 at 1360 and 390 px
with a height of 900. A seeded shuffle followed by the reverse order
gives ABBA or BAAB for each pair. The order of widths and timing modes
also alternates. Each mode warms up twice and records 12 bursts of
four open and cancel pairs per session. Each activation plus refresh
is timed synchronously. Focus, native modality, C snapshots, frame
hash checks and idle probes are outside those intervals. Plain runs
use no stage wrappers. Traced runs time additional calls. The mirror
includes show, close and explicit focus. Geometry reads occur inside
the host or the mirror depending on the version. Never add overlapping
stages or subtract percentiles to infer a component time.

The [raw report](reports/benchmarks/dialog-matrix.json) stores stage
sums per burst, timings and estimates in microseconds. For median and
p95 the analysis resamples complete paired sessions 2,000 times with
seed 6901, then recomputes pooled statistics and contrasts. Main effects
average the two differences holding the other factor constant. The
interaction is h1r1 − h1r0 − h0r1 + h0r0. The release delta is candidate
minus base. Negative changes favor the update. Intervals use the 2.5th
and 97.5th percentiles. With only eight sessions and a shared host these
intervals are exploratory. No device or compositor latency is measured.

Linux x86_64 6.18.64, Chromium 156.0.8078.79. Median / p95 in ms for
96 samples per row and release. The last column is the paired 95%
interval for the p95 change in ms.

|Width|Mode|da6e8c3|Early positioning|p95 change interval|
|---:|---|---:|---:|---:|
|1360|Plain|25.390 / 58.125|26.330 / 57.545|−18.440 to +20.380|
|390|Plain|22.488 / 43.315|24.105 / 36.660|−108.060 to +11.370|
|1360|Traced|25.655 / 73.680|27.533 / 65.445|−19.395 to +118.610|
|390|Traced|23.235 / 37.950|24.248 / 39.275|−11.950 to +9.025|

All current release change intervals include zero for both statistics.
The plain p95 point estimates fell while median times rose. Retain the
change for first-focus geometry. The historical renderer contrast for
the plain median was −3.618 ms at 1360 (−5.559 to −0.754) and −3.401 ms
at 390 (−6.789 to −0.345). All historical p95 contrasts span zero.
The earlier p95 rise cannot reliably be attributed to the renderer.

The slowest traced candidate burst at 1360 spent 177.250 ms of 193.405
in mirror synchronization, including 10.845 in showModal and 22.640 in
explicit focus. At 390 the slowest spent 113.985 of 182.050 in mirror
synchronization and 29.520 in presentation. These are elapsed call
durations. Without a scheduling trace they cannot separate descheduling
from browser execution. The JS host grew 1,217 bytes and declarations
grew 178 bytes. Both WASM binaries are unchanged from da6e8c3.

### Explicit Accordion batches (#70)

Serve trusted site archives in sibling base/ (96f5f06 source, 7cc17cb
Pages) and candidate/ directories under DIR. Run
`python3 scripts/bench_accordion_batch.py DIR > result.json`.
See [raw timings](reports/benchmarks/accordion-batch.json). Each of four
Chromium launches contributes twelve samples per method, workload and
pointer position after four warmups. Seed 7017 shuffles site order and
reverses it in paired launches. Tests run in isolated pages with the
inspector closed. The even sequence alternates two IDs four times.
The odd sequence toggles each three and five times respectively.

For 390 px scalar with the pointer over a header, alternating dispatch
medians were 1,402.5 µs (old), 3,050 µs (current ordinary) and 710 µs
(batch). Current ordinary median time through paint rose in six of eight
comparisons. Investigate this variance before inferring a causal change.
Batch saved 20–57% through paint versus current ordinary across cases.
A separate instrumented pass here measured 3,130 vs 492.5 µs of focus
calls and 55 vs 10 µs checking membership. Nested intervals overlap.
The batch requests final focus only. No consistent frame latency gain.
The adapter grew 3,089 bytes, TS declarations 310 and each WASM 399.

### Dialog scroll reads and thread time (#71)

Archive Pages 7105b23 under DIR/base and the generated release under
DIR/candidate. Run `python3 scripts/bench_dialog_cpu.py DIR` for the
[initial experiment](reports/benchmarks/dialog-cpu.json) and repeat with
`--repeat-plain` for a separate untraced experiment. Test reduction with
`python3 scripts/test_dialog_cpu.py`. Each sample sums eight synchronous
activate and stepNow pairs, excluding state checks, idle verification and
frame waits. Each experiment uses eight Chromium launches with reduced
motion, two widths and 96 measured samples per width and build. Resample
paired sessions 2,000 times for percentile intervals on the difference of
pooled medians and nearest-rank p95s. The small number of sessions and
shared CPU limit generalization.

Initial order is randomized and reversed in the next session. Each page
has two warmups. Traced pages are separate from plain ones. DevTools
timeline timestamps bracket the mirror in memory. Only renderer-thread
events fully enclosed in these brackets count. The median style update
count fell from 35 to 31 and layout from 15 to 11 at both widths. The
slowest old 390 px mirror sample took 164.55 ms elapsed and 134.80 ms of
renderer main thread CPU. This includes synchronous style and layout.
No fully enclosed MajorGC or MinorGC events appeared. It cannot rule
out other GC work or establish the cause of a prior outlier.

At 390 px the initial plain median moved from 25.33 to 25.15 ms and
p95 from 47.45 to 59.48 ms. Both intervals span zero. At 1360 px the
median rose by 5.44 ms [2.09, 11.42] and p95 by 19.38 ms [8.03, 35.22].
These plain results override any inference of a speedup from event counts.
The follow-up uses two independent pages per width, no traces, ABBA or
BAAB twice with two warmups then three measured bursts per block.

In the [untraced repeat](reports/benchmarks/dialog-repeat.json) the
390 px median rose 0.78 ms and p95 fell 15.71 ms. At 1360 px the median
fell 1.73 ms and p95 fell 3.05 ms. All four repeat intervals span zero.
The earlier desktop slowdown did not reproduce. Retain the redirect
fix and four fewer layout events without claiming a latency improvement.

### Ordinary Accordion dispatch (#72)

Generate four historical sites with
`python3 scripts/prepare_accordion_matrix.py DIR` in a new path outside
the repository. The host is Pages 7cc17cb. The adapter (j) and renderer
(w) independently select release 96f5f06 (0) or 622d604 (1). The
loader checks both a manifest and separate pins in docs-app.js.
Update the pins to the verified renderer digests and recompute SRI
on the local copies. Discard these sites after measurement.
Extract Pages 83d9fc5 under DIR/base and the 81254df build under
DIR/candidate. Both scalar and SIMD128 binaries match across this
release pair. The JS adapter grows by 1,030 bytes and docs-app.js by 48.

Run the following from the repository with Chromium and Playwright.

```sh
python3 scripts/test_accordion_matrix.py
python3 scripts/bench_accordion_matrix.py DIR > raw.json
python3 scripts/bench_accordion_visible.py DIR --trace --samples 4 > gate.json
python3 scripts/analyze_accordion_matrix.py raw.json gate.json > result.json
```

[Raw samples and paired estimates](reports/benchmarks/accordion-matrix.json)
cover the even sequence from #70. The first header starts focused.
Eight alternating activate calls make seven immediate focus transfers.
Each sample times dispatch alone and dispatch through synchronous paint.
Each includes a single paint, no follow-up or idle paint, final DOM and
C checks and a framebuffer hash comparison across builds. The checks,
initial focus, frame waits and hash calculation are outside the intervals.
Each page visits both pointer positions with two warmups and ten samples
per position. Eight plain launches randomize site and width order, reversing
it and the pointer order on alternate sessions. Resample whole sessions
2,000 times for percentile intervals on differences of pooled medians
and nearest-rank p95s. Small session counts, shared-host noise and multiple
comparisons limit interpretation. There is no multiple-testing adjustment.

Two further launches instrument the same bursts. Each cpu pair is
elapsed and renderer main thread CPU time in microseconds. Each probes
triple is the number of C focus notifications, time in membership checks
in microseconds and menu attribute writes. Tracing and wrappers add cost.
The separate redirect test moves focus again inside focusin and records
whether the DOM and the next C snapshot agree with that choice.

The historical full-pair change could not be isolated to one layer.
For example, the newer renderer with the older adapter raised the
390 px header median through paint by 560 µs and lowered the 1360 px
parked median by 667.5 µs. Both historical adapters preserved the
redirect in the DOM. Only the newer adapter reflected it in C.

The pre-merge pair reduced duplicate C notifications and closed
menu writes from seven each to zero on every traced burst. Median
membership time across instrumented cases moved from 62.5 to 52.5 µs.
Parked 1360 px dispatch fell from 2,027.5 to 1,365 µs (paired change
−662.5 µs, 95% interval −1,072.5 to −55 µs). Through paint, the parked
medians fell 370 and 722.5 µs at 390 and 1360 px. Over the header the
medians rose by 60 and 185 µs respectively. All release intervals for
median and p95 through paint span zero. Claim the removed duplicate
work and redirect fix only.

The separate #68 gate recorded no idle or follow-up paints at either
width. Each build and width had 160 idle checks and 96 additional
parked-pointer windows with no extra paint. Outside the measured windows
the baseline logged one paint at each width and the update logged two
at 390 px and zero at 1360 px. The report preserves these counters.

### Combined release check (#72)

An independent change to native tile scheduling (7510e9b) landed
during publication. The POSIX thread pool is disabled for WASM, but
the renderer refactor changed both binaries. With DIR/base still at
83d9fc5, use the site built at 62611fb for DIR/candidate. Rerun the
three measurement commands above, adding --pair to bench_accordion_matrix
and analyze_accordion_matrix only. The pair mode runs two sites in fresh
sessions and excludes the historical sites. Do not combine samples or
attribute differences between experiments to individual changes.
[Combined results](reports/benchmarks/accordion-merged.json) include
the repeated #68 gate. Scalar grew from 267,822 to 267,829 bytes and
SIMD128 from 275,603 to 275,612 bytes.

Through-paint medians rose in all four merged cases. Only the 390 px
parked interval excluded zero, 1,662.5 → 1,980 µs (+317.5 µs, 95%
interval +82.5 to +547.5 µs). All p95 intervals crossed zero. Both builds
passed the idle and follow-up gates. The merged build logged two
outside-window paints at 390 px and one at 1360 px, the base zero.
The experiment does not isolate the renderer from the adapter. See #75.

## Portable combobox (#74)

Run `python3 scripts/bench_combobox.py` after building the site. See
[original trials](https://github.com/olgunozoktas/gpui-c/blob/2211bf4/reports/benchmarks/combobox.json). See #76 for the subsequent comparison.
Chromium 156.0.8078.79 ran three sessions in seeded fixture order, two
warmups and eight measured iterations per cell per session. The script
checks focus, row count (up to eight), active option and exact selection.
These are browser viewport sizes on Linux. No hardware display, mobile
OS, C renderer or external library comparison is implied.

100,000 options, median / nearest-rank p95 in ms, 24 samples per row

| Width | Mount | All match | Full to one | Ten to one | No match | Arrow down |
| --- | --- | --- | --- | --- | --- | --- |
| 390 | 53.24 / 152.84 | 8.10 / 18.94 | 5.00 / 17.35 | 1.69 / 4.48 | 4.80 / 11.06 | 0.42 / 6.40 |
| 1440 | 43.21 / 90.71 | 5.58 / 6.87 | 4.42 / 8.94 | 1.34 / 2.44 | 3.49 / 7.07 | 0.37 / 0.88 |

Mount includes normalization and duplicate validation but excludes input
generation. Other columns include synchronous dispatch and forced layout.
The two single-result edits alternate order and exclude prefix setup.
A new substring search still scans all rows. Typing a longer prefix
compacts prior match indices in place. The frame metric reaches the next
animation callback. It cannot establish paint completion. Full search
median to that callback was 16.57 / 16.68 ms at the two widths.

After forced GC with the source array live, median JS heap plus backing
store deltas were 7,311,334 and 7,315,967 bytes mounted. After destroy,
retaining the picker handle, deltas were 1,014 and 5,647 bytes. Compare
[the earlier run](https://github.com/olgunozoktas/gpui-c/blob/a856b2c/reports/benchmarks/combobox.json)
at 1,311,694 and 1,316,327 bytes after destroy before clearing the temporary
key set. Three observations per cell are noisy and exclude browser RSS.
The picker module is 14,955 bytes (4,598 gzip level 9). The complete
example ZIP is 14,120 bytes. Large initial mounts can block a frame.

## Accordion merge repeat (#75)

From a clean checkout with the Pages history available, use a fresh external
directory and run the timed commands without other builds or test runs.

```sh
work=$(mktemp -d)
python3 scripts/prepare_accordion_matrix.py "$work/sites" --merged
python3 scripts/bench_accordion_matrix.py "$work/sites" > "$work/raw.json"
python3 scripts/bench_accordion_visible.py "$work/sites" --trace --samples 4 > "$work/paint.json"
python3 scripts/analyze_accordion_matrix.py "$work/raw.json" "$work/paint.json" --merged > "$work/result.json"
python3 scripts/test_accordion_matrix.py
python3 scripts/test_shadow_parity.py "$work/sites"
```

[Raw measurements and summary](reports/benchmarks/accordion-repeat.json)
and [interactive site section](https://olgunozoktas.github.io/gpui-c/performance/#accordion-repeat).
The preselected comparison is 390 px, pointer parked, median of eight
alternating ordinary activations through one synchronous step. The 390 px
view uses scalar WASM and 1360 px uses SIMD128. A width change also changes
the renderer variant. Both releases and all four combinations run in each
browser session. Each pair of neighboring visits compares the same adapter
across renderers or the published endpoints. Randomize blocks within widths
and reverse the complete order in the next session. Center the heading before
either pointer condition and check scroll and hover throughout. Recheck
redirects, active focus, one paint, no pending paint and framebuffer hashes.

Published inputs are Pages 83d9fc5 and c92f95f with provenance 80fc0cf
and 62611fb. The first source differs from 8855ac2 only in reports.
The four local cells use equivalent runtime inputs for 8855ac2 (j0w0),
81254df (j1w0), 7510e9b (j0w1) and 62611fb (j1w1). They are reconstructed
from verified artifacts. The old docs host stays fixed apart from required
binary pins and script integrity. The actual releases additionally include
a change to the closed sidebar handler. The first experiment in #72 used
different ordering and pointer setup. Do not pool across experiments.

After two warmups, pool ten samples per cell from eight sessions. Use
nearest-rank p95 and 2,000 matched whole-session bootstrap draws for 95%
percentile intervals. The interaction is the adapter effect with the newer
renderer minus that with the older one. The JSON key historical is the
combined change on the frozen host. The step metric subtracts dispatch per
sample. Two separate traced sessions time WASM step, canvas presentation,
accessibility synchronization and main-thread CPU. Wall less thread time
includes waiting and scheduler effects. Instrumented samples cannot explain
a particular untraced outlier. Intervals are exploratory with eight sessions
and multiple outcomes. No compositor, GPU or physical mobile timing is implied.

Chromium 156.0.8078.79 on Linux (AMD EPYC 9V74). At 390 px parked,
the two published sites measured 2,372.5 and 2,107.5 µs. Median change
−265 µs [−740, +462.5], p95 change +6,890 µs [−11,265, +14,950].
Four session medians rose and four fell. Dispatch changed by −262.5 µs
[−567.5, +300] and synchronous step by −37.5 µs [−197.5, +167.5].
On the frozen host, the combined median changed by +230 µs [−42.5, +515].
The interaction was −172.5 µs [−1,222.5, +640]. Neither this comparison
nor the conditional effects identified a cause for the earlier slowdown.
At both widths and both pointer positions every published-page median and
p95 change through the step had an interval spanning zero.

Traced medians in the primary case were 407.5 → 367.5 µs for WASM step,
102.5 → 95 for canvas update, 80 → 80 for control synchronization and
95 → 101 for wall time less main-thread CPU. All instrumented bursts
eliminated seven duplicate focus notifications with the new adapter.
Only the updated documentation host also eliminated seven writes to a
closed menu. Keep the redirected focus fix. No runtime change follows
from these timings. This experiment excludes the subsequent layout
update at 834fe5e.

## Combobox mount and first edit (#76)

Build the site first and keep other builds and test suites idle. Fetch
the gh-pages history if a2b9e49 is absent. From the repository root run

```sh
work=$(mktemp -d)
python3 scripts/bench_combobox_mount.py > "$work/raw.json"
python3 scripts/analyze_combobox_mount.py "$work/raw.json" > "$work/paired.json"
python3 scripts/bench_combobox.py > "$work/search.json"
python3 scripts/test_combobox_mount.py
python3 scripts/test_combobox.py
```

[Paired samples](reports/benchmarks/combobox-mount.json) and
[standalone search, keyboard and heap results](reports/benchmarks/combobox.json).
Chromium on Linux, 390 and 1440 CSS pixels. Both sides use a fresh page
with identical styles and agent code. The previous package is from Pages
a2b9e49. The source strings exist before timing. Within each session both
builds run back to back at each size. Reverse order in the next session.
Eight browser sessions use two warmups and eight measured iterations each.
A concurrent-build pilot is excluded. Values in each paired array are
previous, then updated. Intervals resample whole matched sessions 2,000
times with seed 7601. They describe pooled median differences. Nearest-rank
p95 is sensitive to outliers. The primary metric spans mount, focus, first
all-match edit and layout in a single task. Subsequent edits force a miss
and a full scan for the final key. Verify the live descendant, row bound,
correct key, focus and teardown each time. The separate search workload
also measures prefix extension and keyboard movement with intervening frames.
Do not combine the two workloads. Heap observations use CDP after forced GC
and include backing storage. The original choices and destroyed handle
stay reachable. Neither process RSS nor physical display time is measured.

Chromium 156.0.8078.79 on the same Linux machine. Median ms before → after.
The last column gives the paired interval for the combined change in ms.

| Width | Options | Mount | Through first edit | p95 through first edit | 95% interval |
| --- | ---: | --- | --- | --- | --- |
| 390 | 100 | 0.94 → 0.88 | 4.24 → 4.05 | 9.38 → 8.50 | −1.52 to +0.60 |
| 390 | 10,000 | 3.11 → 3.34 | 6.38 → 7.00 | 11.43 → 10.11 | −0.27 to +1.18 |
| 390 | 100,000 | 43.69 → 36.82 | 50.98 → 42.62 | 114.29 → 98.18 | −17.80 to +4.71 |
| 1440 | 100 | 0.91 → 0.97 | 4.18 → 4.50 | 8.75 → 17.09 | −0.46 to +0.90 |
| 1440 | 10,000 | 3.37 → 3.70 | 7.47 → 8.19 | 22.22 → 13.09 | −0.82 to +2.02 |
| 1440 | 100,000 | 44.66 → 30.55 | 52.06 → 38.49 | 137.11 → 89.68 | −21.00 to −0.57 |

At 100k the updated build had a lower combined median in six of eight
sessions at each width. Only the 1440 px combined interval excluded zero.
First edit alone was 5.51 → 5.35 and 5.34 → 5.20 ms. A miss took
3.13 → 2.86 and 3.00 → 2.87 ms. The last match took 3.55 → 3.50 and
3.50 → 3.60 ms. All these individual search intervals include zero.
Both 10k combined medians rose. The 100-row desktop p95 also rose.
No uniform speedup is established. Large synchronous mounts can still
block input. At 100k all 16 paired heap observations fell, from about
7.32 MB to 5.61 MB (23.4%). The destroyed handle accounted for roughly
6 KB of extra JS heap. The module grew 988 bytes, 316 bytes after gzip
level 9. The example ZIP grew 315 bytes.

In exploratory 100k Chromium probes, splitting the original work into
passes cost about 23 ms to copy rows, 14 ms to validate keys and fields,
11 ms to build search strings and 0.1 ms to reserve match indices (medians
of ten). The instrumented candidate spent about 0.95 ms creating and
publishing controls after validation. These probes alter the workload
and do not sum to the production timings. Direct iteration with row
objects still took about 7.26 MB. Growing separate arrays took about
5.89 MB. Reserving space in those arrays up front reduced that further.
The paired experiment above measures only the two shipped versions.

## Portable team directory (#77)

Build the site, then run `python3 scripts/bench_directory.py` without
concurrent builds. The script reads the directory package under
`_site/ui/src`. It checks focus, row bounds, selection, duplicate-name
order, an exact last-address query, empty results and teardown.
[Original sessions](https://github.com/olgunozoktas/gpui-c/blob/61e1028/reports/benchmarks/directory.json) and
[performance chart](https://olgunozoktas.github.io/gpui-c/performance/#directory).

Each data set contains equal-name pairs in a deterministic permutation.
The first of every seven rows is unavailable. The test mounts the table,
selects five eligible rows, advances one page, sorts the full name column
ascending, then searches for the last address and for a term with no match.
The selected set survives both filters. Only six body rows are mounted.
Stable tie breaking uses the original index. The first sort allocates
normalized sort keys and an index array. Both searches scan in sorted
order. Pagination and visible selection reuse the current result set.
Returning a selected-key snapshot to a callback additionally costs time
proportional to the number selected. No callback is installed for timing.

Three separate Chromium launches, shuffled condition order with seed 7701,
two warmups then eight samples per condition per launch. Each timing
includes synchronous command dispatch. Layout samples end after reading
the section height. They do not measure display or network time. No
comparison to a native table or a physical mobile device is implied.
Median and nearest-rank p95 pool 24 samples. Tail estimates are noisy.
CDP heap observations after forced GC include backing storage and exclude
the pre-existing input. A separate mount measures before and after sorting,
then after destruction with the handle still retained.

Chromium 156.0.8078.79, Linux. Values below are median / p95 ms through
layout at 100,000 records. The linked report includes 100 and 10,000 rows.

| CSS px | Mount | Sort | Search | Miss | Page | Bulk |
| --- | --- | --- | --- | --- | --- | --- |
| 390 | 45.02 / 95.06 | 64.27 / 245.61 | 43.17 / 63.88 | 39.04 / 59.52 | 1.74 / 3.23 | 0.78 / 1.18 |
| 1440 | 65.61 / 136.48 | 74.37 / 96.48 | 53.74 / 106.22 | 50.15 / 160.59 | 3.43 / 4.61 | 0.94 / 1.37 |

Median extra heap at 100k measured 10,066,111 bytes mounted, 13,666,634
sorted and 5,096 after destruction at both widths. The JS and CSS specific
to the directory total 6,422 bytes when separately gzipped at level 9.
The full example ZIP is 14,217 bytes. The first sort and subsequent scans
can block interaction. Follow #78 to investigate the cost of nonsequential
access before choosing a different indexing strategy.

## Directory filter projection (#78)

Build the verified site first. Ensure gh-pages history includes 8d630e2,
then run the timing scripts serially on an idle machine.

```sh
work=$(mktemp -d)
python3 scripts/bench_directory_pair.py > "$work/directory-pair.json"
python3 scripts/bench_directory.py > "$work/directory.json"
python3 scripts/test_directory.py
python3 scripts/test_combobox_mount.py
```

[Paired measurements](reports/benchmarks/directory-pair.json),
[separate #77 workload](reports/benchmarks/directory.json) and
[public comparison](https://olgunozoktas.github.io/gpui-c/performance/#directory-pair).
Each pair uses the old and new modules with identical CSS, agent helper
and generated inputs. The module digests, compressed sizes, ZIP sizes
and order of visits are in the paired JSON. Six independent Chromium
sessions, two warmups then four measured iterations per page. The builds
are adjacent within each size and width. Seed 7801 shuffles blocks,
then the next session reverses the entire order. The clock starts with
a generated data set already in memory. The first interaction includes
mount, first name sort, checking a tied pair, focus, exact-address query
and layout. Individual timings include a forced layout read. These
measurements exclude network, compositing and physical display latency.

After the exact match, append one character, restore the address, try a
different miss, match every record, filter by status, clear the filters,
reverse the same column, advance a page and select eligible members.
The unsorted query follows a reset. This does not measure cold browser
startup. Heap observations are JS heap plus backing storage after forced
collection on an additional mount, after sorting and after destroying
the retained handle. They exclude peak temporary memory and browser RSS.
All pairs list baseline then candidate. Intervals are percentiles from
2,000 paired whole-session resamples of pooled median differences.
With six sessions, intervals are exploratory. The nearest-rank p95 is
the second highest of 24 samples.

Chromium 156.0.8078.79 on Linux. The paired 100,000-member comparison is
below. Median times in ms include forced layout. Brackets show the interval
for the change, updated minus previous.

| Action | 390 px | 1440 px |
| --- | --- | --- |
| Mount, sort and search | 199.54 → 158.57 [−122.70, +7.31] | 236.38 → 140.08 [−109.04, −52.90] |
| Mount | 65.39 → 70.84 | 69.64 → 55.53 |
| First sort | 81.10 → 80.67 | 85.56 → 75.05 |
| Sorted search | 49.39 → 5.51 [−54.26, −38.31] | 57.92 → 6.07 [−55.84, −46.33] |
| Miss | 59.58 → 5.38 | 61.28 → 5.13 |
| All match | 35.40 → 8.48 | 38.24 → 9.10 |
| Reverse direction | 80.40 → 14.83 | 90.69 → 15.11 |
| Next page | 2.89 → 2.99 | 3.59 → 3.55 |
| Page selection | 0.80 → 0.90 | 1.17 → 0.84 |

All six session medians improved for sorted search and reversing direction
at both widths. The combined median fell in five and six sessions respectively.
The 390 px combined interval includes zero. Intervals for initial sort,
mount, paging, bulk selection and unsorted search include zero at both widths.
Combined p95 at 1440 px rose from 297.73 to 362.09 ms while 390 px fell from
323.27 to 250.57 ms. At 100 rows both combined medians rose about 0.5 ms
and both p95 values increased. The 10k combined changes were mixed. There
is no claim of a universal win. Sorted JS heap stayed near 13.67 MB at
100k, with about 5 KB after destroy. Filtered sorted scans use an additional
temporary byte per input record, about 100 KB at 100k. JS grew 1,120 bytes,
383 bytes after gzip. The ZIP grew by 383 bytes to 14,600.

Exploratory 100k probes on the generated member names compared scanning
indirectly, sequential filtering with rank-based reordering and marking
source membership then projecting through display order. Rank reordering
took about 33 ms when every row matched, versus about 4.5 ms using flags.
It offered little advantage on a single result. These isolated probes
exclude DOM updates and guided the implementation choice. They are not
release timings. The shipped implementation uses sequential reads, a
temporary flag array for sorted queries and a direct filter on at most six
previous matches for an extension. Reversing the permutation and restoring
equal-key runs avoids sorting the same column again.

## GSAP-C adapter revision trial (#79)

On Linux with both git histories available locally, run from this repository.

```sh
bash scripts/build_gsap_pair.sh ../gsap-c /tmp/adapter79
python3 scripts/bench_gsap_pair.py /tmp/adapter79 > /tmp/adapter79.json
```

Use a fresh output directory. Requires GCC 14.2, Clang/LLD 19, CMake,
Ninja, Chromium and Python Playwright. The script archives GPUI-C
0072186886c5f094d204f969fc7f8f1268c413e0 twice. Only the isolated second
manifest changes. The C11 private core and C23 adapter use the release-gsap,
web-scalar-gsap and web-simd128-gsap presets at -O3. The adapter driver links
the resulting archives. No separate gsap_host.c is linked.

[Data](reports/benchmarks/gsap-pair.json) uses old = f234a8d2daaf633b45c752640926923e0777d1fb
and new = 67721f0c1a167711029aa153795e11fd6d399cbc.
Each visit stores peak requested bytes through the first step, final weighted
X checksum and twelve batch means in ns/op. Each case lists active count and
batch length. The -1 sentinel means create, bind 512, start and immediately
cancel each tween, step, validate, read all slots and destroy per operation.
Other cases advance the same 512 bindings at 1/240 s with 0, 8 or 512 long
Power2 Out tweens. Setup, four warmup batches and final checks are excluded
from step timing. Debug allocator checks cover post-setup frame allocations
and retained allocations at destroy. They exclude process and browser memory.

On one AMD EPYC 9V74 Linux host, Chromium 156, six alternating visit pairs
shared loaded modules. The browser used performance.now and native used
perf_counter_ns. Reported p50 uses the pooled median, p95 and p99 use nearest
rank (p99 equals the maximum of 72 batch means). Timer quantization and
within-process correlation limit small differences. These are adapter costs,
excluding scene paint and presentation. Compare the 48-step output trace
separately across both revisions and browser variants. Snapshot rows hold
step flags, low framebuffer hash, accessibility tuples and active count.

| 512 active | Pin µs | Candidate µs | Faster candidate visits |
|---|---:|---:|---:|
| Native | 11.93 | 11.43 | 5/6 |
| Scalar | 18.36 | 17.58 | 5/6 |
| SIMD128 | 17.19 | 19.14 | 1/6 |

Retain the pin. The candidate added 12,320 requested bytes and grew scalar
and SIMD128 by 6,386 and 6,967 bytes. No steady frame allocations or retained
adapter allocations were observed. The separate upstream host has no
equivalent at the pin. Its standalone results cannot predict this path.

## Four-track cache trial (#80)

```sh
bash scripts/build_gsap_pair.sh ../gsap-c /tmp/adapter80 cache
bash scripts/check_gsap_cache.sh /tmp/adapter80
python3 scripts/bench_gsap_cache.py /tmp/adapter80 > /tmp/gsap-cache.json
python3 scripts/test_gsap_cache.py
```

Use the same clean Linux prerequisites and GPUI-C revision as #79. The
optional cache argument keeps its old and new trees and adds dbd6da1.
The default two-version invocation still uses the original driver.
[Raw data](reports/benchmarks/gsap-cache.json) identifies all revisions,
including cache = dbd6da181e68a64580318af228b51c7c628762e2.
The regression tests consume the committed trial. Keep future runs separate.
The native check uses the private headers of each archive, tests the
one/four/five boundary and records exact requested engine bytes for
64/256/128/256 and 1024/2048/128/2048 targets/tweens/timelines/events.

Six fresh Python and Chromium processes ran the six permutations of three
versions on AMD EPYC 9V74, GCC 14.2 and Clang 19 at -O3. The trial follows
#79 batch timing and units with new target values. Dense input arguments
512, 2048 and 2560 encode 512 bindings times one, four and five channels.
Each result holds setup peak bytes, weighted final property checksum and
12 batch means in ns/op after four warmups. Dashboard substitutes null
and the final hash for peak and checksum. Each batch times eight calls to
gpui_web_step during sidebar motion at 16 ms simulated intervals. Excludes
creation, initial paint, trigger, hash reading, disposal and presentation.
Each revision must render eight times and end on matching changed pixels.
The separate 48-step trace covers all six full modules. Framebuffer hashes
are 32-bit comparisons. The trace also compares agent IDs, roles, flags,
values and bounds. This trial times the private adapter and excludes the
standalone upstream host. The earlier pilot overlapped verification at
startup and is excluded. Process medians are the unit for comparisons.

| 512 × 4 median µs | Pin | 2.5 | 2.6 | 2.6 wins vs pin | 2.6 p95 µs |
|---|---:|---:|---:|---:|---:|
| Native | 21.01 | 24.52 | 15.43 | 5/6 | 33.55 |
| Scalar | 24.02 | 23.44 | 22.07 | 6/6 | 32.81 |
| SIMD128 | 25.59 | 27.34 | 23.83 | 4/6 | 42.19 |

At five properties the cache falls back to linked tracks. Against 2.5
the 2.6 medians rose from 23.44 to 24.29 µs native and 27.73 to 28.32 µs
SIMD128. Scalar fell from 28.52 to 26.56 µs. Dashboard results were split
3/6 vs the pin on both WASM targets. The public table includes batch p95
and p99 (nearest rank on 72 means, p99 is the maximum), lifecycle, idle
and sparse costs. A 240 Hz budget is 4,166.67 µs. Step times cannot predict
device latency. Timing noise, timer resolution and shared host scheduling
matter here. Report absolute costs alongside win counts.

## Private GSAP memory (#81)

Start with GPUI-C 195dc23 and the verified f234a8d dependency. Linux
x86-64 AMD EPYC 9V74, GCC 14.2 C11/C23, Clang 19 WASM -O3, Chromium 156.
Stock and compact builds use identical renderer sources. Choose new output
directories and keep the experimental links out of the public site.

```sh
GPUI_OFFLINE=1 bash scripts/prepare_deps.sh
for profile in stock compact; do
    compact=OFF
    if [ "$profile" = compact ]; then compact=ON; fi
    for p in release-gsap web-scalar-gsap web-simd128-gsap; do
        dir=/tmp/arena81-$profile/$p
        cmake --preset "$p" -B "$dir" -DGPUI_GSAP_COMPACT="$compact"
        cmake --build "$dir" -j4
    done
    /tmp/arena81-$profile/release-gsap/test_gsap_adapter
done
bash scripts/test_gsap_coexist.sh /tmp/arena81-compact/release-gsap
bash scripts/prepare_arena_trial.sh /tmp/arena81-stock /tmp/arena81-compact /tmp/trial81
python3 scripts/bench_gsap_arena.py --stock /tmp/trial81/production/stock --compact /tmp/trial81/production/compact > /tmp/arena.json
python3 scripts/bench_gsap_arena.py --stock /tmp/trial81/large/stock --compact /tmp/trial81/large/compact --require-eight --rounds 1 > /tmp/arena-eight.json
```

Native engine struct size fell from 2,138,912 to 69,488 bytes. Default
engine arena requests fell from 3,442,784 to 1,373,360 bytes. The full
adapter including slots and event storage fell from 3,715,376 to 1,645,952
bytes (55.7%). No live debug allocations remained after teardown. These
are requested sizes, excluding allocator overhead and resident memory.
The compact engine still permits the default 1,024 bindings and 2,048
tweens. The capacity change only applies to three private plugin arrays.

[Production](reports/benchmarks/arena.json) records six alternating pairs
of fresh Chromium processes per WASM target, 760 × 320, initial memory
16 MiB, maximum 256 MiB. Each visit has one cold operation, four warmups,
twelve timed samples in ns/op. Creation includes the initial gallery.
First redraw times the first dashboard step. Active work averages eight
animated redraws. Idle averages 32,768 unchanged calls. Lifecycle includes
creation, selection, first redraw and destruction. The public table uses
the median of visit medians and nearest-rank p95 over 72 samples.
These are CPU measurements subject to timer precision and shared-host
noise. They exclude physical presentation. All builds matched the #80
48-step output trace. Inspect cold timings separately in the raw files.

[Experimental](reports/benchmarks/arena-eight.json) changes only the linker
maximum to 1 GiB. Its single timing visit is excluded from timing claims.
Read memory.buffer.byteLength after each successful creation and after
teardown. The 256 MiB pair mounted two before rejection, the 1 GiB pair
mounted eight and rejected the ninth. The engine saving does not imply
that the full application uses 55.7% less memory. The production first
mount fell from 114,294,784 to 112,328,704 bytes. Eight experimental
mounts fell from 912,195,584 to 895,746,048 bytes. Memory pages stay
allocated after destruction. Subsequent mounts can grow memory further.

After integrating the renderer change 35598e5, first redraw medians
increased 325 → 375 µs scalar and 300 → 375 µs SIMD128. Active redraw
p95 changed 487.5 → 512.5 µs scalar and 487.5 → 425 µs SIMD128. Lifecycle
medians fell 2.775 → 2.700 ms scalar and 2.650 → 2.400 ms SIMD128.
The memory reduction is deterministic for these builds. The timings do
not establish a general speedup. The pre-merge pilot is excluded.

## On-demand WASM interning (#82)

The previous release is 161503d (Pages 4bb2a18). The isolated candidate
9a4b332 predates the upstream SIMD change 401d078. Production 4a33d4b
includes both. Linux x86-64, AMD EPYC 9V74, Clang 19 -O3, Chromium 156,
760 × 320, scalar and SIMD128 with a 256 MiB ceiling. Read the profiles
in [release](reports/benchmarks/interner.json) and
[isolated](reports/benchmarks/interner-isolated.json) as stock = old,
compact = candidate. Both already use the #81 compact GSAP configuration.

| GSAP build | Before | After |
|---|---:|---:|
| First mount, linear memory | 107.125 MiB | 43.125 MiB |
| Concurrent mounts, first and second pass | 2 / 2 | 5 / 5 |
| Scalar module | 269,852 bytes | 270,177 bytes |
| SIMD128 module | 277,625 bytes | 278,028 bytes |
| Scalar active redraw median / p95 | 321.875 / 525 µs | 362.5 / 850 µs |
| SIMD128 active redraw median / p95 | 215.625 / 300 µs | 268.75 / 475 µs |

Six alternating fresh browser pairs per variant with the #81 sampling
rules. Timings include the two changes together. The separate isolated
run showed mixed timing results. Never attribute the full timing delta to
either change alone. Both production snapshots matched the 48-step trace.
The [plain build](reports/benchmarks/interner-plain.json) opened six then
five instances after teardown versus two then two. See #85. A failed mount
can grow linear memory. High water after destruction includes reusable pages,
and does not indicate the live allocation count.

[CPU samples](reports/benchmarks/interner-cpu.json) use Clang 19 on Linux.
Six permutations of the old native, current native and forced chunked
algorithms. Each fresh process inserts 100k unique 16-byte keys then performs
ten lookup passes. Median insert rates were 10.16, 7.70 and 9.27 M/s.
Duplicate throughput was 29.89, 33.00 and 37.71 M/s. All duplicate passes
allocated zero and teardown released all tracked storage. The native virtual
arena is accounted separately. This compares storage algorithms on one CPU.
The chunked Linux measurement cannot predict browser throughput.

To reproduce, build web-scalar, web-simd128 and the matching -gsap presets
in separate checkouts at the listed revisions. Package using web_package.
Keep historical JSON unchanged and compare results outside the repository.

```sh
python3 scripts/test_interner_wasm.py
python3 scripts/bench_interner.py > /tmp/interner-cpu.json
python3 scripts/bench_gsap_arena.py --stock ../previous/dist/web-gsap --compact dist/web-gsap > /tmp/interner.json
python3 scripts/test_plain_mounts.py ../previous/dist/web dist/web > /tmp/interner-plain.json
```

## Native account example

Linux x86-64, AMD EPYC 9V74 cloud host, GCC 14.2 C23 -O3, release-gsap.
Run `cmake --preset release-gsap`, `cmake --build --preset release-gsap --target bench_account`
and `python3 scripts/bench_account.py` (Linux wait4, ImageMagick convert for PNG export).
[Raw process samples](reports/benchmarks/native-account.json) include 101
forced frame steps after ten warmups per process, five processes per view.
The script checks identical PPM bytes within each view on that host.

| View | Startup median | Peak RSS median | Redraw median | Redraw p95 |
|---|---:|---:|---:|---:|
| 390 × 640 light, both errors | 16.56 ms | 16,028 KiB | 94 µs | 289 µs |
| 1120 × 760 dark, initial form | 17.69 ms | 18,324 KiB | 131 µs | 227 µs |

Startup includes app creation through the first empty frame. Peak process RSS
includes PPM output. Redraw percentiles pool 505 cached-content headless
software frames per view. These are different scenes. They exclude display
presentation, typing and network, and establish no comparison with Zed,
browser engines or mobile hardware. The GSAP WASM packages grew by 1,650 B
(scalar) and 1,466 B (SIMD128) over 68dca43 with the added API surface.

## WASM remount capacity (#85)

Compare 8cab264 with the source revision in reports/provenance-gsap.json.
Chromium 156.0.8078.79 on Linux x86-64, AMD EPYC 9V74, clang 19 -O3.
Use the web-scalar and web-simd128 presets, then the same pair with -gsap.
Run web_package, web_verify and web_test from each scalar build. Keep
separate before and after bundles. With Python Playwright and Chromium run

```sh
python3 scripts/test_mount_cycles.py OLD/web OLD/web-gsap --observe
python3 scripts/test_mount_cycles.py dist/web dist/web-gsap
python3 scripts/test_allocator_wasm.py
python3 scripts/test_canvas_growth.py
python3 scripts/bench_gsap_arena.py --stock OLD/web-gsap --compact dist/web-gsap
taskset -c 2,3 python3 scripts/bench_gsap_arena.py --rounds 10 --stock OLD/web-gsap --compact dist/web-gsap
```

One module per scenario, 760 × 320, eight slots, 256 MiB maximum. Counts
show initial fill → tenth refill. Retained MiB are final linear memory
after teardown. Addressable pages include unused space. They exclude
browser, GPU and process overhead. Scalar and SIMD128 agreed in every row.

| Profile and release sequence | Old count | New count | Old MiB | New MiB |
|---|---:|---:|---:|---:|
| Plain, extra failed creation | 6 → 5 | 6 → 6 | 255.69 | 254.69 |
| Plain, full teardown | 6 → 5 | 6 → 6 | 255.69 | 254.69 |
| Plain, alternating slots | 6 → 6 | 6 → 6 | 255.69 | 254.69 |
| GSAP, extra failed creation | 5 → 4 | 5 → 5 | 255.81 | 255.88 |
| GSAP, full teardown | 5 → 5 | 5 → 5 | 229.88 | 214.06 |
| GSAP, alternating slots | 5 → 5 | 5 → 5 | 227.81 | 214.06 |

The initial one-dashboard footprint stayed 43.125 MiB. Exact growth retry
lets the deliberately failing GSAP case use one more 64 KiB page. All four
modules grew 957 bytes. In a separate exploratory reverse-release scalar
probe without scene exercises, the old GSAP count reached three. The
controlled series above uses ascending release and exercises reduced motion.
Do not combine the two workloads.

GSAP medians in µs, median of visit medians, alternating order. Each visit
includes four warmups and twelve samples, eight active frames per sample.
Creation includes the gallery. Lifecycle adds one dashboard step and teardown.
These samples exclude browser display. The repeat constrained process affinity
to two logical CPUs on a shared host. Other work, including verification,
overlapped parts of these measurements. Results do not establish causation.

| Workload | Six pairs before → after | Ten pairs before → after |
|---|---:|---:|
| Scalar active | 359.375 → 359.375 | 406.25 → 400 |
| SIMD128 active | 268.75 → 293.75 | 303.125 → 315.625 |
| Scalar lifecycle | 2600 → 2675 | 2825 → 2800 |
| SIMD128 lifecycle | 2075 → 2225 | 2350 → 2500 |

[Before](reports/benchmarks/mount-before.json) · [After](reports/benchmarks/mount-after.json) · [Initial timing](reports/benchmarks/mount-timing.json) · [Repeat](reports/benchmarks/mount-repeat.json) · [Timing follow-up](https://github.com/olgunozoktas/gpui-c/issues/87)

## Dashboard controls (#87)

Compare 8cab264 and efb580d with Chromium 156 on Linux AMD EPYC 9V74,
Clang 19 optimized WASM. Use the GSAP distributions built at those revisions.
Run each comparison with NEW against itself first. Retain both runs.

```sh
taskset -c 2,3 python3 scripts/bench_gsap_arena.py --rounds 10 --stock OLD --compact NEW
taskset -c 2,3 python3 scripts/bench_dashboard_pairs.py OLD NEW
python3 scripts/profile_dashboard.py NEW
python3 scripts/probe_heap.py build/web-simd128-gsap
```

[Data and order effects](https://olgunozoktas.github.io/gpui-c/performance/#dashboard-control)
are in reports/benchmarks/dashboard-*.json. The #85 SIMD128 slowdown did not reproduce
consistently. Identical binaries differed by +225 µs on lifecycle in the process control,
versus −175 µs across revisions. Within-page comparisons gave 0 and −15.625 µs.
The original regression remains unexplained. A separate instrumented allocator build
counted zero heap activity in eight active frames. Synthetic alternating frees still
visited 523,776 nodes for 2,048 blocks. Reuse can have quadratic aggregate cost.
At 100 µs sampling, gpui_renderer_render accounted for 5,286/5,930 redraw leaf samples
and gpui_fenwick_init for 3,161/6,597 lifecycle samples. These are sampled stacks.

## Uniform lists (#88)

[Results and raw data](https://olgunozoktas.github.io/gpui-c/performance/#uniform)
compare c06f3f6 (efb580d builds) to the uniform WASM scene. Repeat the first and third
commands above with these distributions. Run scripts/test_plain_mounts.py OLD_PLAIN NEW_PLAIN
and scripts/test_mount_cycles.py NEW_PLAIN NEW_GSAP. The latter checks an initial fill
and ten refills under full teardown, partial turnover and one extra create at capacity.
Both variants reached the eight-slot ceiling with and without GSAP. One GSAP module
grew to 28.375 MiB from an initial 16 MiB, compared with 43.125 MiB previously.
GSAP SIMD128 creation fell from 2.225 to 1.025 ms and lifecycle from 2.500 to 1.325 ms.
Active redraw moved from 300 to 312.5 µs. Keep small changes provisional given #87.
The new lifecycle profile still includes 396/3,051 Fenwick initialization samples.

Build the Release bench_uniform target and run pinned to CPU 2. Four warmup pairs precede
40 alternating pairs under the debug allocator. Each list has 1,000,000 rows of height 24.
Median init fell from 13.145 ms to 160 ns while 4,096 checked jumps rose from 90.579 to
101.410 µs and the first edit from 1.252 µs to 12.783 ms. Live height payload moves
from zero to 16,000,008 bytes at that edit. An application expecting early edits can use
gpui_vlist_init to avoid the deferred allocation. No comparison to Zed or device GPU here.

### Release recheck

The isolated trial uses a4ec94a. Release 7d326b9 also incorporates 879073b.
See reports/benchmarks/release88-*.json. Repeating the same commands against
c06f3f6 gave 2.300 → 1.050 ms for SIMD128 creation and 312.5 → 312.5 µs for
active redraw. Scalar redraw went from 378.125 to 418.750 µs. Some other checks
overlapped this run. Separate renderer cost from host load before attribution.
Run python3 scripts/test_uniform_trace.py OLD NEW with plain paths and again with
GSAP paths to compare 43 list frames per target including agent geometry.

## Dashboard idle (#89, #90)

[Plot and trials](https://olgunozoktas.github.io/gpui-c/performance/#dashboard-idle) ·
[Raw data](reports/benchmarks/dashboard-idle.json)

Rebuild web-scalar-gsap and web-simd128-gsap with the same pins and Clang 19
at c06f3f6 (base), a4ec94a (list), 879073b (renderer) and 7d326b9 (both).
Collect the two WASM files in a directory per revision. The gate trial changes
the web dashboard read path only. Check the module hashes in the raw data.
On Linux AMD EPYC 9V74 with Chromium 156, run the following with T set to
scalar and simd128. Start with A and B both pointing to 7d326b9. Next use
base against each of list, renderer and both. Finally run both against the gate.

```sh
taskset -c 2,3 python3 scripts/bench_dashboard_pairs.py "$A" "$B" --pairs 6 --blocks 8 --target "$T"
taskset -c 2,3 python3 scripts/profile_dashboard.py "$B" --target "$T" --idle-only
taskset -c 2,3 python3 scripts/bench_gsap_arena.py --rounds 10 --stock "$A" --compact "$B" --require-eight
python3 scripts/test_dashboard_idle.py "$A" "$B"
```

Profile only the last pair on each side. The eight-slot check and idle trace
also use this pair. Profiles use 524,288 warmup calls and 4,194,304 measured
calls per module at a requested 100 µs sampling interval. The startup trial
uses separate processes and a shorter eight-frame burst. The block trial uses
one fresh browser per visit, alternating load order and reversing execution order
on adjacent blocks. After four warmups, each block times 96 redraws with an action
every eight frames, eight create/step/destroy operations alongside a live dashboard,
and 32,768 idle calls on a separate fresh handle. The hash, skip count, accessibility
IDs, active tween count and wake are checked outside the idle timer. Each step
advances synthetic time by 16 ms. The imported clock returns zero. The JS timer
includes the call boundary. No presentation, energy or device latency measurement.

Median of per-visit medians, scalar then SIMD128, in ns per forced idle call:
180.1 → 115.2 and 180.1 → 113.7. Both modules grew by 14 bytes.
The paired table takes a median of within-block differences per visit and then
a median across visits. The difference of two plotted medians can differ from
that paired estimate. Relative to each baseline median, paired active differences
were +1.76% and +0.22% for the gate against −3.64% and +3.98% in identical-build
controls. Renderer-only active differences were +5.74% and +4.09%. Both changes
together measured +7.60% and +1.10% versus the original base. These point estimates
suggest investigating scalar drawing. They cannot establish the exact cause.
No comparison to Zed GPUI, native GPU rendering or mobile hardware in this series.

In the separate ten-pair trial (four warmups, twelve samples per visit),
idle medians were 248.0 → 160.2 ns scalar and 273.1 → 157.2 ns SIMD128.
Eight-frame burst medians were 396.875 → 425 µs scalar and 325 → 312.5 µs
SIMD128. Lifecycle was 1.500 → 1.575 ms and 1.400 → 1.350 ms respectively.
Thus the idle improvement repeated, while the scalar burst and lifecycle
regressions merit follow-up. The chart above uses the longer block experiment.

## WASM tile rows (#91, #92)

[Release plot](https://olgunozoktas.github.io/gpui-c/performance/#tile-rows) ·
[Raw data including the two rejected patches](reports/benchmarks/tile-rows.json)

Linux AMD EPYC 9V74, Chromium 156.0.8078.79, Clang 19 wasm32 -O3. For each
revision, build web-scalar-gsap and web-simd128-gsap and put both modules
in one directory. The first control runs 71f3bd9 against itself. Compare
71f3bd9 against each rejected patch separately and against cc4ed57. For
the final two comparisons use 3ac3c6f against cef778f so both sides include
the concurrent extreme-radius corrections. Set T to scalar and simd128 in turn.

```sh
taskset -c 2,3 python3 scripts/bench_dashboard_pairs.py "$A" "$B" --target "$T" --pairs 6 --blocks 8
python3 scripts/test_tile_pixels.py "$A" "$B"
python3 scripts/test_dashboard_idle.py "$A" "$B"
python3 scripts/test_uniform_trace.py "$A" "$B"
```

Run scripts/probe_flat_tiles.py against the original 71f3bd9 build before
applying a patch. This temporary instrumented build does no timing. One first
paint and 96 redraws yielded 124,314 eligible rounded rows of 403,538,
including 25,326 of 66,140 rows in the outer arc bands. Separately,
scripts/profile_dashboard.py BASE --target scalar sampled gpui_renderer_render
at 9,242 of 9,922 redraw leaf samples. The distance shortcut changed scalar
redraw time by +0.1% and SIMD128 by −1.6%, inconclusive. Inline constant
loops generated 192 extra i32.store instructions across three call sites
even in SIMD128. Both repeats were slower. The shipped helper is out of
line, with 32 i64.store or 16 v128.store instructions in the measured builds.
Inspect with llvm-objdump -d. Source-over retains ordinary blending unless
the incoming quad is fully opaque and exactly 64 pixels wide after clipping.

Block timing uses the 760 × 320 workload and estimator in the dashboard
idle section. Six Chromium processes alternate load order. Four warmups
precede eight measured blocks of 96 redraws per variant in each process.
The paired change is the median across visits of the median within-block
differences, divided by the baseline median of visit medians. The same-binary
control moved +1.0% scalar and +0.1% SIMD128. Individual visits vary more.
P95 describes block averages, not individual frames. There is no display
or GPU measurement here.

| Active paired change | Scalar | SIMD128 |
| --- | ---: | ---: |
| Before concurrent fixes, first | −12.8% | −3.4% |
| Before concurrent fixes, repeat | −13.4% | −6.8% |
| Release, first | −7.1% | −2.5% |
| Release, repeat | −14.5% | −5.6% |

On the release repeat, idle increased by 6.9 ns scalar and 6.1 ns SIMD128.
SIMD128 lifecycle moved −118.8 µs then +50.0 µs. The release modules grew
580 and 418 bytes respectively. The native Release bench_renderer executable
had identical SHA-256 before and after packed writes in each comparison.
We make no native speed claim.

A separate taskset -c 2,3 run of scripts/bench_gsap_arena.py --rounds 10
--require-eight --stock BASE --compact WIDE compared 71f3bd9 with cc4ed57.
Its shorter eight-frame bursts measured 425 → 340.625 µs scalar and
325 → 300 µs SIMD128. SIMD128 creation rose from 1,050 to 1,100 µs.
Use the paired release trials for the final integrated renderer.

### Wayland account process timing (#93)

The release-gsap executable on Linux x86-64 (AMD EPYC 9V74, GCC 14.2)
took **32.91 ms median** from launching `account_app --wayland --smoke`
through the first frame submission and process exit. [21 samples](reports/benchmarks/wayland-account.json)
after one warmup, including teardown and process scheduling, with Sway 1.10.1
already running on a private 1120 × 760 headless pixman output. This measures
neither physical display latency nor GPU work. Do not compare it with a
redraw, X11 MapNotify, or a Zed window opening measurement.

Build account_app and test_account_wayland with xkbcommon, then run
`python3 scripts/test_account_wayland.py --bench /tmp/wayland.json`
with sway, swaymsg and wtype available. Add `--capture /tmp/errors.png`
with grim for a screenshot. Only synthetic input is used.

### Windows x64 account input under Wine (#94, #95)

[Raw samples](reports/benchmarks/win32-account.json) from an AMD EPYC 9V74
Linux x86-64 host, GCC MinGW 14 -O3, GSAP off, Wine 10.0 and Xvfb
1360 × 900 × 24, scale 1. Run `cmake --preset win64-mingw`, build
`test_account_win32` and run `test_account_win32.exe --bench` five times
in the same display. Each process warms up 12 Tab movements and measures
102 per window, cycling through all three fields with agent focus checks
after each timed interval. The timer starts before posting the key pair
and ends when the GPUI frame step returns after StretchDIBits. It excludes
the demo sleep, compositor and physical display latency.

| Client size | Median | p95 | Samples |
|---|---:|---:|---:|
| 390 × 640 | 0.810 ms | 1.315 ms | 510 |
| 1120 × 760 | 1.776 ms | 2.702 ms | 510 |

Percentiles pool all five processes, using nearest rank for p95.
The Win32 Noto Sans subset increased this unstripped account executable
from 532,556 to 562,299 bytes. [Before](docs/account-win32-legacy.png)
and [after](docs/account-win32.png) show the same empty form.

An earlier paired experiment on the legacy font directly passed RGBA
to GDI via BITMAPV4HEADER and BI_BITFIELDS. This saved a 4-byte-per-pixel
scratch buffer and the initial 1120 × 760 client captures matched exactly.
Across five alternating pairs the compact median rose from 0.901 to
1.128 ms and desktop from 2.314 to 3.265 ms. We retained BGRA conversion.
The later font run was separate and cannot establish a font speedup.
These measurements establish no hardware or Zed comparison.

### Embedded font fallback (#96)

[Raw samples and atlas hashes](reports/benchmarks/portable-font.json).
Linux x86-64 cloud host, AMD EPYC 9V74, GCC 14.2 C23 -O3,
GSAP off, no system fonts. Each sample shapes 95 printable ASCII
characters and 12 Turkish letters into an empty 512 × 512 atlas.
The timer includes glyph lookup and rasterization. Engine creation,
atlas verification, teardown and display work are excluded. Each of
six rotating process rounds includes ten warmups then 101 measured
calls per size per implementation. The table pools all 606 samples
per cell and reports median and nearest-rank p95 in microseconds.

| Size | Original 5×7 | Scalar Noto | Optimized Noto |
|---|---:|---:|---:|
| 14 px | 84.19 / 209.88 | 18.90 / 52.83 | 12.75 / 28.54 |
| 26 px | 302.09 / 553.72 | 445.67 / 895.16 | 190.41 / 364.75 |

The legacy font produces a different image. The two Noto implementations
share glyph metrics and produced identical full-atlas hashes at both sizes.
Native code decodes packed samples in pairs at baked sizes and reuses two
interpolated rows at other sizes. The no-system-font account benchmark
executable grew from 146,672 to 175,408 bytes. Existing WASM binaries
were unchanged. The measurements exclude cached redraw and device input.

Reproduce from a checkout with a9162ca in its history. The reference flag
selects the scalar loop only when compiling the isolated text object.

```sh
cmake --preset release -B build/no-font96 -DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=TRUE -DGPUI_ENABLE_VULKAN=OFF
cmake --build build/no-font96 --target bench_fallback bench_account
dir=build/no-font96
git show a9162ca:src/text/text_engine.c > "$dir/legacy.c"
cc -Iinclude -Isrc -Isrc/text -std=c2x -O3 -DNDEBUG benchmarks/bench_fallback.c "$dir/legacy.c" "$dir/libgpui_c.a" -lm -pthread -o "$dir/legacy"
cc -Iinclude -Isrc -std=c2x -O3 -DNDEBUG -DGPUI_WEB_BUILD=1 -c src/text/text_engine.c -o "$dir/ref.o"
cc -Iinclude -Isrc -std=c2x -O3 -DNDEBUG benchmarks/bench_fallback.c "$dir/ref.o" "$dir/libgpui_c.a" -lm -pthread -o "$dir/scalar"
python3 scripts/bench_fallback.py "$dir/legacy" "$dir/scalar" "$dir/bench_fallback" "$dir/portable-font.json"
```

The [compact](docs/account-portable.png) and desktop account PPM renders
matched between this host and Linux ARM64 under QEMU 10.0.13, byte for byte.
Run each architecture's bench_account with `compact` or `desktop` and a
PPM output path. The SHA-256 digests were
`27bf3b5950eea2641808a6c27a97ca06d9c9b946930ca4134b8f26c355dfe553`
and `3c65b4025cc22c1ffa63d98f7973324364cc443c4eb8478b7e42234be0005458`
respectively. ARM emulation was used only for correctness.

### Native account editing (#97)

[Raw timings](reports/benchmarks/native-account-edit.json) for the handler
in examples/account.c on Linux x86-64, AMD EPYC 9V74, GCC 14.2 -O3.
Each pair appends a single character and removes it with Backspace.
The email starts with 96 ASCII bytes and the password count starts at zero.
Each process times 101 batches of 4,096 pairs per field and character
after ten warmup batches. The table reports the median and nearest-rank
p95 of 606 batch averages per cell, in ns per pair. This excludes window
events, dispatch queues, painting, layout and presentation.

| Character | Email median / p95 | Password median / p95 |
|---|---:|---:|
| x at 2d54cc3 | 22.26 / 46.95 | 10.28 / 23.99 |
| x | 20.96 / 38.42 | 9.75 / 19.83 |
| ş | 22.50 / 50.74 | 15.16 / 32.74 |
| ₺ | 24.36 / 60.80 | 19.88 / 41.00 |

The original handler rejected non-ASCII. A separate one-byte branch
duplicated validation and yielded mixed ASCII medians (21.55 and 9.48 ns)
with higher tails. We kept the simpler shared loop. Scheduling noise
limits interpretation of small differences.

Build the no-font96 library as above. Compile the same benchmark with
each form implementation and rotate process order across six rounds.
Only the original version needs --ascii-only.

```sh
dir=build/no-font96
git show 2d54cc3:examples/account.c > "$dir/previous.c"
for form in "$dir/previous.c" examples/account.c
do
  cc -std=c2x -O3 -DNDEBUG -Iinclude -Iexamples benchmarks/bench_account_edit.c "$form" "$dir/libgpui_c.a" -lm -pthread -o "$dir/$(basename "$form" .c)-edit"
done
"$dir/previous-edit" --ascii-only
"$dir/account-edit"
```

### Short account windows (#98)

The old form scaled everything down to fit. The new layout preserves larger
targets by changing field placement. Heights below come from the agent tree.
Times are full invalid-form CPU redraws in µs, baseline a195f53 → responsive.
Each cell pools six processes with 10 warmups and 101 timed redraws each.
Order alternated per pair. p95 uses nearest rank.

| Physical pixels | Email height in logical units | Median µs | p95 µs |
|---|---:|---:|---:|
| 390 × 240 | 22 → 44 | 71.2 → 79.8 | 322 → 1228 |
| 720 × 280 | 25.67 → 44 | 88.0 → 127.4 | 369 → 413 |
| 560 × 160 | 14.67 → 44 | 33.9 → 61.1 | 95 → 137 |
| 780 × 480 at 2× | 22 → 44 | 104.8 → 155.8 | 240 → 658 |

The updated form draws more pixels. All four medians increased and the
tail varied widely on this shared host. Profile the slow frames before
making latency claims. Desktop and compact reference images were unchanged.
[Samples and image hashes](reports/benchmarks/account-viewport.json).
Linux x86-64, AMD EPYC 9V74, GCC 14.2, embedded font, headless. This
excludes OS keyboard handling, presentation, touch and GPU timing.

```sh
d=$(mktemp -d)
cmake --preset release -B "$d/build" -DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=TRUE
cmake --build "$d/build" --target bench_account
git archive a195f53 examples/account.c examples/account.h src/text/ui_codepoints.h | tar -xC "$d"
mkdir "$d/benchmarks"
cp benchmarks/bench_account.c "$d/benchmarks/"
for version in old new; do
    src="$d"
    if [ "$version" = new ]; then src="$PWD"; fi
    gcc -std=c2x -Iinclude -O3 -DNDEBUG "$src/benchmarks/bench_account.c" "$src/examples/account.c" "$d/build/libgpui_c.a" -lm -pthread -o "$d/$version"
done
python3 scripts/bench_account_viewport.py "$d/old" "$d/new" "$d/results.json"
```

### Portable AppKit event path (#86)

On Linux x86-64 (AMD EPYC 9V74, GCC 14.2, Release -O3, no LTO), the
portable translator, window ring, GPUI queue and result checks took
25.43 ns per key at the median and 35.09 ns at p95 of batch averages.
[Raw timings](reports/benchmarks/macos-events.json) come from one process
with 10 warmup batches and 101 timed batches. Each batch alternated 2048
synthetic Turkish letters and 2048 reverse tabs. One letter emits two
events. A reverse tab emits one. Any mismatch or unconsumed event fails
the run. Sort batch_ns and divide entries 50 and 95 (zero-based) by 4096.

```sh
cmake --preset release
cmake --build build/release --target bench_macos_events
build/release/bench_macos_events
```

This is a portable CPU baseline. It excludes NSString conversion, native
dispatch, rendering, presentation and display latency. The previous host
did not normalize controls, so it has no equivalent workload. Profile
AppKit frame allocation and retained bytes on a Mac before tuning the
new immutable image storage.

### Android account adapter (#99)

On the Linux x86-64 host (AMD EPYC 9V74, GCC 14.2, release -O3, no LTO),
the headless adapter used one rendered 780 × 480 frame at 2×. Each sample
measures 2048 operation pairs with state checks. After 10 warmup batches
per case the process recorded 101 batches. Divide the sorted batch_ns
entries 50 and 95 (zero-based) by 2048 for median and p95 of batch means.

| Pair | Median ns | p95 ns |
|---|---:|---:|
| Append ş and delete it | 27.31 | 53.12 |
| Activate password then email by ID | 73.07 | 114.90 |

[Raw batch data](reports/benchmarks/android-account.json). Run
`cmake --build build/release --target bench_android_account` and
`build/release/bench_android_account` after configuring the release preset.
The host checks the agent snapshot and focus and invalidates the window.
JNI, device dispatch, rendering, IME and physical input latency are excluded.

Two consecutive local builds produced identical 559,129-byte unsigned APKs
(SHA-256 da97a10555ab0947815640855a99124d7839c2d33eb39b2a05eeeff81fb56220).
This covers one build directory and toolchain. The test-signed APK was
565,872 bytes. Its stripped arm64-v8a and x86_64 libraries were 251,144
and 280,168 bytes respectively. See [build guide](ports/android/README.md).

### Android composition adapter (#100)

On Linux x86-64 with GCC 14.2 at -O3, bench_android_account --ime measured
69.27 ns median and 138.78 ns p95 per insert, replace and clear cycle across
[101 batch averages](reports/benchmarks/android-ime.json) of 2,048 cycles.
This excludes Java, JNI, keyboard events, rendering and display. Two local
builds produced identical 577,615-byte unsigned APKs. A 586,494-byte test
package passed v2/v3 signature checks and 16 KB alignment checks.

### Performance lab initial resources (#107–108)

On Chromium 156.0.8078.79, Linux, 1360 × 960, a fresh browser context
loaded /gpui-c/performance/ over local HTTP. At network idle we summed
decodedBodySize for navigation and resource entries before any interaction.

| Build | Entries | Decoded bytes | WASM bytes |
| --- | ---: | ---: | ---: |
| fb13206 | 8 | 601,002 | 285,441 |
| Tabbed reports with saved theme | 6 | 323,599 | 0 |

The initial resource bodies were 46.2% smaller in this check. This includes
HTML, scripts and CSS. The live module now loads on demand. Compression,
wire overhead, cached loads, transfer time and paint latency are outside
the measurement. Run scripts/test_performance_tabs.py to check that static
navigation makes no WASM request and that the local benchmark still runs.

### Browser benchmark series (#109)

The [local lab](https://olgunozoktas.github.io/gpui-c/performance/#bench-live)
retains the latest 12 successful measurements in memory. Start a fresh series
when changing power settings or browser conditions. Save JSON before a reload.

As a functional check on Linux x86-64, Chromium 156.0.8078.79 completed six
keyboard activations in each of two browser contexts. The 40-step dashboard
trace used an 800 × 500 offscreen window and returned the same low 32 bits
of the image hash in both contexts. The timer includes resetting the scene,
window setup, idle work, hashing and teardown. It excludes browser display.

| Browser configuration | Median | Minimum | Maximum | Excluded |
| --- | ---: | ---: | ---: | ---: |
| [Auto, SIMD128, 1360 px](reports/benchmarks/live-browser-simd128.json) | 35.95 ms | 27.50 ms | 50.80 ms | 0 |
| [Forced scalar, 320 px](reports/benchmarks/live-browser-scalar.json) | 106.75 ms | 91.90 ms | 150.70 ms | 0 |

These are separate smoke tests under shared host load and different viewport
sizes. Do not infer a speedup or tail latency from these samples. During
development some seek batches fell below clock resolution. A failed measurement
excludes the entire run. The UI reports the exclusion and preserves prior data.
Reproduce with scripts/test_live_benchmarks.py --output /tmp/gpui-local.

### Virtual list clock resolution (#110)

[Chart](https://olgunozoktas.github.io/gpui-c/performance/#seek-clock) ·
[Samples, module hashes and sizes](reports/benchmarks/seek-clock.json)

On Linux x86-64 with Chromium 156.0.8078.79 and Clang 19.1.7 -O3 GSAP
builds, one pass of 4,000 seeks over 200,000 rows returned no measurable
duration in 31/64 scalar and 29/64 SIMD128 trials. Repeating the same
offsets 64 times per clock interval reduced those counts to 0/64 each.
Rounding the clock down to 1 ms in a separate simulation changed the
combined count from 123/128 to 0/128. This improves timing resolution.
It adds work and does not demonstrate faster list access.

| Passes | Scalar median batch | SIMD128 median batch |
| ---: | ---: | ---: |
| 32 | 1.80 ms | 1.90 ms |
| 64 | 3.60 ms | 3.75 ms |
| 128 | 7.50 ms | 8.00 ms |

All three longer variants returned positive durations on both clocks in
this run. We chose 64 to double the work per tick relative to 32 while
keeping the interval near half that of 128. Each module grew by 42 bytes.
The timed loop excludes setup and drawing. It reuses offsets in the first
four million layout units and reports microseconds per seek. It does not
measure scrolling latency or cold-cache behavior.

Run `python3 scripts/bench_seek_clock.py old p32 p64 p128 --passes 1 32 64 128`
with four directories containing the corresponding scalar and SIMD128
builds. The old pair is from d72d1ed. Vary the outer pass count in the
benchmark and its normalization together. Each clock uses eight warmups
and 64 rotating samples per build. Record host and compiler metadata with
the JSON before publication.

### Scalar and SIMD128 dashboard pairs in Chromium (#115)

[Recorded comparison](https://olgunozoktas.github.io/gpui-c/performance/#worker-pairs) ·
[Run locally](https://olgunozoktas.github.io/gpui-c/performance/#bench-live) ·
[Samples and module hashes](reports/benchmarks/dashboard-pairs.json)

Chromium 156.0.8078.79 on Linux x86-64, both GSAP builds from ffae9af.
The four sessions in the JSON follow the first test matrix in order,
320 px auto, 320 px forced scalar, 1360 px auto and 1360 px forced scalar.
The selection affects the main page only. The separate worker always loads
both modules and uses the same 800 × 500 dashboard. For each session one
SIMD128-first warmup pair precedes four timed pairs alternating the first
build, starting with scalar. All 16 measured pairs are included.

| Build | Minimum | Median | Maximum |
| --- | ---: | ---: | ---: |
| Scalar | 87.90 ms | 105.35 ms | 121.30 ms |
| SIMD128 | 28.90 ms | 34.50 ms | 52.30 ms |

The ratio of pooled medians was 3.05× on this machine. Timers enclose
gpui_web_run_parity_trace, including reset, window setup and teardown,
40 simulated frame steps, idle work and final hashing. Module loading,
self-test, handle allocation, JS output comparisons and physical display
are excluded. All ten calls in each worker matched in sidebar width,
dialog opacity and first bar height at each step, plus the low 32 bits
of the final framebuffer hash (d5952527). These checks do not establish
pixel equality at every step. Browser scheduling and CPU frequency vary.

Run `python3 scripts/test_dashboard_pairs.py --output build/pairs` after
generating the docs. Keep the four real downloads. Exclude the synthetic
failure cases from published data. The live view shows one session at a time.

### Cold documentation script bodies (#116)

[Chart](https://olgunozoktas.github.io/gpui-c/performance/#docs-scripts) ·
[Resource inventory](reports/benchmarks/docs-scripts.json)

Chromium 156.0.8078.79 on Linux loaded the same decoded JS body sizes
on three fresh contexts per route and release using a local HTTP server.
The table compares 589c55e with the on-demand loader.

| Initial route | Before (B) | After (B) | Change |
| --- | ---: | ---: | ---: |
| performance/#worker-pairs | 94,032 | 36,720 | −60.95% |
| api/ | 85,314 | 36,720 | −56.96% |
| performance/#bench-live | 94,032 | 94,813 | +0.83% |
| components/button/ | 85,314 | 86,095 | +0.92% |

Use `python3 scripts/bench_docs_scripts.py PREVIOUS_SITE _site` with
the two complete generated trees. The script checks each Resource Timing
decodedBodySize against its file and rejects repeated script paths. The
test ends when the recorded report is selected, the API controls are
connected or the requested demo is ready. JavaScript totals exclude
WASM binaries, HTML, CSS, images and network headers. These results
cannot predict compressed transfer size, user latency or warm-cache hits.

### Visibility of sign-in and recovery errors (#117–120)

[Chart](https://olgunozoktas.github.io/gpui-c/performance/#account-alerts) ·
[Keyboard checks, paired samples and hashes](reports/benchmarks/account-alerts.json)

Chromium 156 on Linux compared the HTML kit at d7eaa84 and the revised
forms. Place email against the lower edge, press Enter empty, then Tab
and Shift+Tab on login. Each count is a clipped group (label, control and
alert) after two animation frames with a one-pixel tolerance. Test 320 ×
240, 320 × 360, 390 × 360 and 1360 × 820 with 16 and 24 px root text,
both on the page and in a 190 px scroll container.

| Action | Previous clipped | Revised clipped |
| --- | ---: | ---: |
| Submit | 30/32 | 0/32 |
| Tab | 1/16 | 0/16 |
| Reverse Tab | 10/16 | 0/16 |

Run `python3 scripts/bench_account_alerts.py --site OLD_SITE --measure-only`
and `python3 scripts/bench_account_alerts.py` on the generated site.
Use `python3 scripts/bench_account_edit.py --base d7eaa84` for repeated
synthetic input. Per-edit medians across 60 paired blocks of 100 edits
rose from 13 to 14 µs (idle login), 16 to 16.5 µs (invalid login), and
12.5 to 13.5 µs (idle recovery). Invalid recovery stayed at 18 µs but
its p95 rose from 38 to 54 µs. Both versions recorded zero DOM mutations
for an unchanged validation state. Hidden-form CPU measurements include
immediate metadata checks and microtask delivery. They exclude scrolling,
paint and hardware keyboard latency. No speedup is inferred.

## UI Kit updates with cached modules (#121)

Run `python3 scripts/bench_kit_cache.py SITE_d7eaa84 SITE_abf5f90 _site`
with the three built site roots. This historical regression requires the
two specific baselines. It checks Chrome Resource Timing for a cached
account script before the fix and a fresh load after, with one agent module
per document. Each pair starts with a separate browser context per build.
The local server caches JavaScript for one hour and disables other caching.
The test changes a corrected email back to malformed while the password
remains empty and checks the alert, ARIA and public agent state.

[Chromium 156 samples](reports/benchmarks/kit-cache.json) showed 0/3 to
3/3 correct updates on each route. Decoded script bytes including cached
bodies rose from 308,203 to 310,168 in the gallery and 32,434 to 33,089 in
the guide. Script counts held at 26 and 6. These results describe correctness
and script size under a controlled cache policy, not deployment latency.

## Shared theme and Showcase diagnostics (#122–123)

Run scripts/bench_docs_scripts.py with built roots for 3d49266 and the
candidate. [Chromium 156](reports/benchmarks/theme-scripts.json) recorded
identical decoded sizes across three cold contexts per route and build.
Each route grew by 642 bytes overall. The blocking theme script grew by
1,409 bytes and docs-app.js shrank by 767. The reference theme and docs
scripts grew by 457 bytes combined by file size. These are body sizes,
excluding compression and timing. See the Web report under docs-scripts.
scripts/test_theme_scenes.py checks a single allocation and release per
40-frame trace after a variant remount. The observed low framebuffer hash
was 0xd5952527 on both paths. This is a consistency check, not GPU timing.

## Showcase editor work (#124)

Run `python3 scripts/bench_showcase.py OLD_SITE _site` with OLD_SITE built
from f71c685. [Twelve Chromium sessions](reports/benchmarks/showcase.json)
cover three trials per build and variant. Twenty repeat clicks went from
20 redraws to zero. Attempting a dashboard toggle while editing went from
20 redraws to zero. In a separate 40-frame theme sequence, automatic hash
calls fell from 40 to zero with details closed. The test calls the underlying
hash function separately to check final pixels. All 40 updates rendered.
These counts use simulated 16 ms steps and do not estimate GPU time.
Shared docs-app.js shrank from 25,842 to 24,892 bytes. Showcase alone
loads another 4,086 bytes of JS and 1,526 bytes of CSS before compression.

## 100,000-row table (#125)

Run `python3 scripts/bench_table.py OLD_WEB_GSAP dist/web-gsap` with the
published b6ce1a0 baseline. [Raw trials](reports/benchmarks/table-seek.json)
contain four alternating pairs per variant in Chromium 156. Fresh modules
mounted four 800 × 500 instances each. Linear memory fell from 28.9375 to
26.9375 MiB after one mount and from 113.125 to 105.375 MiB after four.
The size includes other demo state and allocator page rounding. It is
neither process RSS nor a change to the 256 MiB ceiling.

Scene 111 had matching low framebuffer hashes at eight offsets including
partial rows and the bottom edge. Scene 3 added cells, so compare its hashes
only between variants of the same build. For scene 111 each session
discarded 16 warmups then measured 64 jumps including a C frame step
and the frame allocation check. Relative wheel deltas in the baseline and
absolute property writes in the candidate targeted the same rows. The
browser clock reported 0.1 ms increments. Median times were 0.6 ms scalar
and 0.5 ms SIMD128 for both builds. Nearest-rank p95 changed from 1.2 to
1.3 ms scalar and 2.0 to 0.7 ms SIMD128. The tails were noisy. No general
speedup is inferred. These results exclude presentation and GPU timing.

## #126 · Cost of visible table semantics

Run `python3 scripts/bench_table_cells.py OLD_SITE _site` with the site
from 4780c75 as OLD_SITE. [Raw measurements](reports/benchmarks/table-cells.json)
cover Chromium 156, Showcase scene 3 at 800 × 500, four alternating pairs per
variant. Each pattern discards eight warmups and times 12 batches of eight
updates per session. Median batch means in µs include the property write,
synchronous WASM step, image upload and DOM updates. Browser paint, GPU
completion and speech are excluded. Endpoint frame hashes matched.

| Variant | Step | Without cells | With cells |
|---|---|---:|---:|
| Scalar | Pixel | 444 | 512 |
| Scalar | Row | 444 | 581.5 |
| Scalar | Distant jump | 431.5 | 1531.5 |
| SIMD128 | Pixel | 444 | 412 |
| SIMD128 | Row | 425 | 506 |
| SIMD128 | Distant jump | 462 | 1100 |

Across 96 updates the [first prototype](reports/benchmarks/table-cells-first.json)
generated 192, 4416 and 18240 child-list mutation records respectively.
Reusing rows reduced these counts to 8, 192 and 1920. The old build had
zero records and no cell semantics. Large jumps still rebuild visible rows.

Single-instance WASM memory after startup stayed at 78,905,344 bytes.
The separate eight-instance mount suite (ten cycles, 760 × 320) recorded
normal GSAP peaks of [215,285,760](reports/benchmarks/table-cells-mounts-before.json)
and [215,482,368](reports/benchmarks/table-cells-mounts-after.json) bytes
(+192 KiB). Plain peaks changed from 212,205,568 to 211,353,600 bytes.
The per-instance C reserve grew by 203 nodes. Linear memory includes
allocator rounding and excludes DOM and process memory.

## #127 · Disjoint inventory ranges

Run `python3 scripts/bench_table_cells.py OLD_SITE _site` against the
02c1888 Pages build. [Raw data](reports/benchmarks/table-jumps.json)
uses the #126 viewport, browser, trace and alternating session design.
Both builds expose 76 data cells initially. Times now exclude observation.
A separate replay counts mutations and verifies final framebuffer hashes.
Compare within this run. Each median and nearest-rank jump p95 below uses
48 batch averages in µs. No browser paint, speech or GPU timing is included.

| Build | Pixel | One row | Jump | Jump p95 |
|---|---:|---:|---:|---:|
| Scalar rebuild | 619 | 718.5 | 1744 | 3000 |
| Scalar reuse | 563 | 613 | 787.5 | 1213 |
| SIMD128 rebuild | 512 | 625 | 1431.5 | 2125 |
| SIMD128 reuse | 488 | 650 | 850 | 1387 |

Jump medians fell in all four session pairs per variant. SIMD128 single-row
time rose 4% in this sample. Across 96 jumps, 1,920 child-list records
(1,824 nodes added and 1,824 removed) fell to zero. In-place writes produced
5,879 character-data and 27,863 attribute records, including canvas state.
Detached subtree initialization in the baseline is outside observer scope.
Linear memory at startup remained 78,905,344 bytes, excluding DOM and JS.

## #128 · Overlap and cell inspection

A [repeat](reports/benchmarks/table-scroll-repeat.json) of the #127
comparison gave 644 → 631.5 µs for one SIMD128 row. The prior 4% increase
did not repeat. Avoid attributing small timing differences to one change.

Run `python3 scripts/bench_table_cells.py OLD_SITE _site` twice with
3a6d585 as OLD_SITE. [First](reports/benchmarks/table-scroll-first.json)
and [second](reports/benchmarks/table-scroll.json) runs use the #127 trace.
Medians pool 96 batch averages per condition in µs across eight alternating
pairs. Each batch includes eight synchronous WASM, upload and mirror steps.
Browser paint and accessibility delivery are excluded.

| Build | Pixel | Row | Jump |
|---|---:|---:|---:|
| Scalar previous | 531 | 612 | 813 |
| Scalar overlap | 506 | 575 | 825 |
| SIMD128 previous | 488 | 637 | 700 |
| SIMD128 overlap | 438 | 531.5 | 775 |

The second untimed replay counted gpui_web_a11y_id calls. Over 96 row
steps these fell from 9,696 to 1,056. Structural changes remained at 192.
Distant jumps had no shared rows, made 9,696 reads in both builds and took
longer in the pooled measurement. Final frame hashes matched.

Run `python3 scripts/bench_table_lookup.py _site` for [lookup data](reports/benchmarks/table-lookup.json).
On Chromium 156 at 800 × 500, each block read the same 19 visible Status cells
128 times. Four pages per variant each ran two warmup pairs and 12 alternating
pairs. Median of 48 block means in µs per lookup, scalar and SIMD128 respectively,
was 2.49 and 2.90 for precomputed selector plus inspect, 1.60 and 1.91 for
inspectTableCell. Snapshots matched. This compares local discovery methods.
It excludes agent IPC and does not compare with inspecting a known ID directly.

## #129 · Jump cost by phase

Run `python3 scripts/bench_table_cells.py --profile-jump OLD_SITE _site`
twice using the 51afbb0 site as OLD_SITE. Chromium 156, Showcase 800 × 500,
76 visible data cells. [First](reports/benchmarks/inventory-profile.json)
and [second](reports/benchmarks/inventory-repeat.json) include four alternating
pairs per variant each. The earlier [prototype](reports/benchmarks/inventory-prototype.json)
retained duplicate cell labels. Its jump medians rose from 813 to 925 µs
scalar and 768.5 to 881.5 µs SIMD128 despite fewer WASM ID calls.

| Build | Pixel | Row | Jump | C frame | Upload | Mirror |
|---|---:|---:|---:|---:|---:|---:|
| Scalar previous | 512 | 550 | 800 | 409.4 | 72.4 | 291.1 |
| Scalar current | 575 | 588 | 800 | 404.2 | 70.8 | 265.1 |
| SIMD128 previous | 512 | 631 | 900 | 370.3 | 72.9 | 309.4 |
| SIMD128 current | 500 | 600 | 788 | 353.6 | 67.2 | 249.0 |

All numbers are microseconds. The first three columns pool 96 uninstrumented
batch averages of eight frames. The last three are independent medians from
64 instrumented batches of 96 jumps each. The replay records setter, WASM,
pixel upload, semantic mirror, callback, residual and total time. These
measurements include clock overhead. Phase medians do not add to the
ordinary jump median. Endpoint hashes matched. Paint and speech are excluded.

Across 96 jumps the mirror read 1,824 IDs instead of 9,696 and wrote 21,984
attributes instead of 27,863. The SIMD128 jump changed from 856.5 to 887.5
µs in run one and 956 to 731 µs in run two. The pooled result varies with
host load. Scalar pixel and row times increased in both runs. Startup WASM
memory stayed at 78,905,344 bytes. The JS loader grew by 981 bytes.

## #130 · Performance report search

Run `python3 scripts/bench_report_finder.py OLD_SITE _site` with 30033d4
as OLD_SITE. [Chromium 156 samples](reports/benchmarks/report-finder.json)
cover the 88-report candidate before adding the results as report 89.
After three warmup blocks, each of 30 blocks repeated four terms 25 times.
The median block mean was 0.141 ms per query and nearest-rank p95 was
0.167 ms. Input dispatch includes filtering, DOM writes and the agent
observer microtask, excluding validation, layout and paint. The harness
checks all result IDs and counts, including one missing term.

Cold page HTML, CSS and JavaScript totaled 78,965 → 82,623 bytes when each
file was compressed separately at gzip level 9 (+3,658 bytes). This models
asset size only. The finder does not request WASM or a separate index.

## #131 · Copying after a manual scroll

Run `python3 scripts/bench_report_share.py OLD_SITE _site` with bf1d031
as OLD_SITE. [Samples and destinations](reports/benchmarks/report-share.json)
use Chromium 156 with reduced motion. Starting at inventory-profile, the
test aligns five other Web headings without navigating, warms up one round
and measures six. It deliberately measures the stale-link case. Neither
version changed history. Times in ms run from a scripted click to entry
into a clipboard stub. They exclude scrolling, actual clipboard I/O and
paint. The functional test separately checks real clipboard and denial.

| Viewport | Previous correct | Current correct | Median before → after | p95 before → after |
|---|---:|---:|---:|---:|
| 1360 × 900 | 0/30 | 30/30 | 0.3 → 0.4 | 0.6 → 1.6 |
| 390 × 844 | 0/30 | 30/30 | 0.3 → 0.3 | 1.3 → 0.8 |

This is a correctness improvement. Desktop request preparation took longer
in this small sample. The browser timer has limited precision.

### Theme retention with persistent storage blocked (#132)

On Linux Chromium 156, use a fresh context at each width, throw SecurityError
from the localStorage getter before loading scripts and leave sessionStorage
enabled. Select Light on ui/account.html. Observe the root theme on Linux
platform docs, reload, UI Kit account and API docs in order.

| Width | 8e8f594 | #132 |
| --- | --- | --- |
| 390 | dark, dark, dark, dark | light, light, light, light |
| 1360 | dark, dark, dark, dark | light, light, light, light |

One sequence per width, no warmup. This measures correctness, not latency.
The blocking theme script grew from 1,593 to 2,150 bytes (643 to 802 bytes
with Python gzip level 9). Hosting compression can differ. Run
`python3 scripts/test_docs_theme.py` for regression and quota coverage.

### Direct task focus (#133)

Run `python3 scripts/bench_task_reveal.py` for [navigation](reports/benchmarks/task-reveal.json)
and `python3 scripts/bench_task_reveal_setup.py` for [setup](reports/benchmarks/task-reveal-setup.json).
Linux x86-64 headless Chromium 156, 1360 × 900. Prebuilt To do tasks,
six visible per page, two warmups, twelve rounds. Check the focused title,
page and card count after every jump. Includes forced layout and excludes
mount, reset, input delays, deferred observers and paint.

| Mounted rows | Target from first page | Median ms | p95 ms |
| ---: | --- | ---: | ---: |
| 600 | 99 synchronous Next clicks to t-594 | 354.15 | 573.00 |
| 600 | reveal t-594 | 3.30 | 7.20 |
| 1,000,000 | reveal t-999999 | 4.75 | 5.40 |

The first pair alternates two paths in one build. Direct access assumes
a known key. No sequential million-row run or shifted-slot scan was timed.
This measures a browser UI Kit workflow, not native GPUI or GPU speed.

Separately, with 100,000 prebuilt records and ten visible, four warmups
and twelve alternating mount pairs including layout gave 82.37 ms at
4f547ac and 72.30 ms with reveal. Concurrent browser tests make these
timings noisy. Four alternating pairs of V8 used heap deltas after forced
GC gave medians of 6,708,760 and 7,102,762 bytes. Budget roughly four extra
bytes per input in this engine. This excludes prebuilt inputs and does
not measure process peak memory.

### Task mutations after direct reveal (#134)

Run `python3 scripts/bench_task_mutation.py` and
`python3 scripts/bench_task_reveal_setup.py --baseline a1a222fca81c`.
[Navigation and edits](reports/benchmarks/task-mutation.json) and
[setup](reports/benchmarks/task-mutation-setup.json) include raw samples.

Linux x86-64, Chromium 156 headless, 1360 × 900. Four fresh sessions alternate
which build mounts first. Within each, three warmups and 30 pairs alternate
execution order. One million tasks in To do, six visible per page. Timing
includes synchronous event dispatch or reveal and forced layout. Check
focus, counts and order outside timing. Exclude setup, reset, paint and
deferred observers. Pooled median / nearest-rank p95 in milliseconds.

| Action | a1a222f | Checked positions |
| --- | ---: | ---: |
| Move last to In progress | 2.00 / 3.90 | 1.75 / 4.20 |
| Return from single-row lane | 1.35 / 2.80 | 1.40 / 2.70 |
| Delete penultimate | 0.95 / 1.80 | 0.70 / 1.50 |
| Undo deletion | 1.60 / 3.20 | 1.40 / 2.40 |
| Reveal t-999996 after deleting first | 2.70 / 5.50 | 2.50 / 4.90 |

The return median and outgoing move p95 increased. Timing includes layout
noise and the return lane has no long search to remove. The initial single
session also showed a slower shifted jump, so avoid inferring a universal
latency win. Multiple earlier moves can still cause a linear search.

Separate mount run with 100,000 prebuilt records and ten visible cards.
Four warmups and twelve alternating pairs gave median mount through layout
of 32.89 and 24.81 ms. No mount algorithm change. Four alternating pairs
after forced GC gave 7,123,156 and 7,124,408 bytes of added V8 heap.
These figures exclude prebuilt inputs and process peak memory.

### Focused task transfers (#135)

Run `python3 scripts/bench_task_focus.py` for the [paired samples](reports/benchmarks/task-focus.json).
Linux x86-64 Chromium 156 headless, 1360 × 900. Move the focused last
selector from a five-card column into an empty column and back, six per
page. Four browser sessions alternate launch order. Each has five warmups
and 30 measured round trips per build with alternating execution order.

| Synchronous action | 159d558 median / p95 ms | #135 median / p95 ms |
| --- | ---: | ---: |
| Move | 1.90 / 4.00 | 1.30 / 3.00 |
| Return | 1.50 / 3.40 | 0.90 / 2.00 |

Across 240 transfers per build, blur and refocus each fell from 240 to
zero. Synchronous mutation records fell from 30 to 13 per move. Timing
includes instrumented change dispatch through forced layout. Setup, checks,
deferred observer work and paint are excluded. This measures the combined
change to DOM movement and metadata writes. The older browser fallback
still refocuses. The workload differs from #134 in size and starting focus.

### Task title feedback (#136)

Run `python3 scripts/bench_task_errors.py` for the
[paired results](reports/benchmarks/task-errors.json). Chromium 156
headless on Linux x86-64 at 1360 × 900. Four sessions alternate launch
order. Each has five warmups and thirty measured pairs with alternating
execution order. Edit one task, save empty, enter spaces, enter 121 ASCII
letters, correct and save. Check ARIA, alert linkage and invalid metadata
synchronously at four checkpoints.

| Correct checkpoints | 4887e76 | #136 |
| --- | ---: | ---: |
| Empty save | 120 | 120 |
| Three spaces | 0 | 120 |
| 121 letters | 0 | 120 |
| Valid correction | 120 | 120 |

Median full-cycle latency remained 4.75 ms. Nearest-rank p95 changed
from 12.00 to 9.00 ms in this run. Includes synchronous checks and final
forced layout, excludes mount, deferred observers, human delays and paint.
These checks measure published state. Screen reader output requires
separate verification.

### Inline login field codes (#137)

Run `python3 scripts/bench_field_codes.py` for the [raw results](reports/benchmarks/field-codes.json).
Linux Chromium 156 headless at 1360 × 900. Four sessions, five warmups and
30 measured pairs each. Alternate build order per session and round.
Submit blank, enter malformed email, correct email, then fill password.
Both builds reported the same errors through errors() and ARIA. Of 600
invalid observations, zero had the matching code directly on the input at
230bb06 and all 600 did after #137. All 360 valid observations in each
build had no error attribute.

Cycle median rose from 3.10 to 3.20 ms. Nearest-rank p95 fell from 7.40 to
6.30 ms in this run. Sum four synchronous actions through forced layout.
Exclude setup, verification, deferred observers and paint. This measures
publication during login, not agent query latency or other form timings.

## Date range picker keyboard navigation (#138)

Run `python3 scripts/bench_period_keys.py` from a checkout containing
5c12d16. [Raw samples and source hashes](reports/benchmarks/period-keys.json)
cover Linux x86-64 and headless Chromium 156 at 1360 × 900. Each of four
sessions alternated build order, with four warmups and 20 measured
batches of 40 synthetic keys per build. From February 1, 2024, repeat
Right, Down, Left, Up. Include forced layout after every key. Exclude
device input, deferred observers, paint and month changes.

| Build | Median per key | p95 per key | tabindex writes per key |
| --- | ---: | ---: | ---: |
| 5c12d16 | 467.5 µs | 712.5 µs | 29 |
| #138 | 350 µs | 720 µs | 2 |

Percentiles describe 80 batch means per build. The median improved in
this run while p95 rose slightly. Separate 40-key audits per session
count writes including unchanged values and check focus and the sole
day tab stop after every step. The write reduction applies to this
29-day calendar. Other month lengths change the baseline.

## Calendar month changes (#139 and #140)

Run `python3 scripts/bench_period_months.py` with e1d4164 available.
[Raw batch timings, audits and source hashes](reports/benchmarks/period-months.json)
cover Chromium 156 on Linux x86-64 at 1360 × 900. Begin on January 1, 2024.
Page down through December and back up through January. Each batch includes
22 synthetic keyboard events, replacement of day buttons, focus and forced
layout. Exclude device input, deferred observers and paint.

| Build | Median per key | p95 per key |
| --- | ---: | ---: |
| e1d4164 | 1.795 ms | 3.109 ms |
| #139 and #140 | 1.627 ms | 2.936 ms |

Four sessions alternate build order, each with four warmups and 20 timed
batches per build. The median and nearest-rank p95 of 80 batch averages
fell by 9.4% and 5.6% respectively in this run. Separate audits per build
checked focus, tab order and 2,680 rejected lookups of previous month IDs.
The timed path uses the first day in a regular document. End-of-month
clamping and modal focus recovery have separate functional tests.

## Unchanged theme restores (#141)

Run `python3 scripts/bench_theme_restore.py` from a8c0a63 with 8f04777 available.
[Raw samples and script hashes](reports/benchmarks/theme-restore.json)
cover Linux x86-64 and Chromium 156. Isolated headers receive synthetic
persisted pageshow events with the saved dark preference unchanged. Four
sessions alternate build order with four warmups and 20 measured batches
of 250 events per header and build. Timing includes event creation,
dispatch and an active mutation observer. Collection and checks are
outside the timer. Percentiles use 80 batch means.

| Header | Median before → after | p95 before → after | DOM mutations per event |
| --- | ---: | ---: | ---: |
| Core | 6.8 → 3.2 µs | 15.6 → 6.8 µs | 2 → 0 |
| UI Kit | 7.6 → 4.0 µs | 14.4 → 12.8 µs | 4 → 0 |

The shared blocking script grew from 2,150 to 3,384 bytes uncompressed.
The measured handler work excludes script loading, actual history
navigation, layout and paint. Use scripts/test_theme_loading.py to
check clicks during HTML loading separately.

## UI Kit closed menu (#143)

Build the site at af8f7be and at this revision. Run
`python3 scripts/bench_kit_drawer.py BEFORE_SITE AFTER_SITE` with the two
site roots. [Raw results and hashes](reports/benchmarks/kit-drawer.json)
cover the account reference in headless Chromium 156 at 390 × 790.
After five warmups, alternate order over 80 paired batches of 100
synthetic clicks on main. Each build checks opening, expected link focus,
Escape and metadata before and after the timing loop.

| Build | Median per click | p95 per click | Menu mutations over 8,000 clicks |
| --- | ---: | ---: | ---: |
| af8f7be | 8 µs | 16 µs | 8,000 |
| #143 | 5 µs | 10 µs | 0 |

Percentiles use batch means. Timing includes event creation and dispatch
with an observer installed. It excludes deferred observers, record
collection, layout, paint, real input and menu opening. Uncompressed
docs.js grew from 5,326 to 6,320 bytes and docs.css from 7,540 to 9,157.
The browser regression suite checks actual pointer targeting separately.

## Core docs mobile target geometry (#144)

Run `python3 scripts/bench_core_drawer.py BEFORE_SITE AFTER_SITE` on built
sites from 7a88196 and this change. [Raw target sizes and hashes](reports/benchmarks/core-drawer.json)
record the pre-commit build, including the HTML revision stamp. Headless
Chromium 156 on Linux opened the web guide for Android at 320 × 790,
390 × 790 and 568 × 320. Test both themes with 100% and 200% root font size.

| Measure | 7a88196 | #144 |
| --- | ---: | ---: |
| Header controls at least 44 CSS px tall at 100% text | 0/18 | 18/18 |
| Maximum header overlap with the drawer | 94.75 px | 0 px |
| Current guide focused and fully visible | 12/12 | 12/12 |

The header count includes menu, search and theme. Expanded navigation
already had 39 targets at least 44 px tall. Counts include rendered
offscreen links. The default portrait header grew from 89 to 101 px,
while the 568 px landscape header shrank from 89 to 53 px. Uncompressed
docs-app.js grew by 1,543 bytes and styles.css by 1,302 bytes. This is
a geometry check. It measures neither input latency nor native Android UI.

## Core documentation search (#146)

Build sites at e28191b and this change. Run
`python3 scripts/bench_docs_search.py BEFORE_SITE AFTER_SITE --layout`
for [samples through layout](reports/benchmarks/docs-search-layout.json).
Omit --layout for the [separate dispatch run](reports/benchmarks/docs-search.json).
The measured page is the Android guide on Linux Chromium 156 at 1360 × 850.
The index is warm. Four warmup batches precede 40 measured paired batches,
alternating order. Each batch repeats the sequence eight times with the
first value as an untimed seed. Audits compare ordered hit IDs, text,
destinations, shared metadata and focus before and after timing.

| Workload | Median before → after | p95 before → after | Result list mutations before → after |
| --- | ---: | ---: | ---: |
| Type data table | 639.4 → 434.4 µs | 871.3 → 642.5 µs | 9,280 → 6,400 |
| Delete to empty | 607.5 → 422.5 µs | 967.5 → 608.8 µs | 9,600 → 6,720 |
| Equivalent query variants | 510.9 → 175.0 µs | 703.1 → 237.5 µs | 1,280 → 0 |
| Repeated misses | 307.8 → 165.6 µs | 418.8 → 240.6 µs | 1,280 → 0 |

The table uses per-input batch means with forced layout after every event.
Count direct child list mutation records including removals, not frames.
Typing and deleting each cover 3,200 measured inputs per build. Each
other workload covers 1,280. Timing includes input assignment, synthetic
dispatch and observer work. It excludes network, device latency and paint.
Without forced layout the typing median was 530.0 → 72.5 µs. This includes
incidental layout and is not a measure of display latency. The uncompressed
docs-app.js grew from 26,943 to 28,933 bytes.

### Performance report search (#147)

Run `python3 scripts/bench_report_updates.py BEFORE_SITE AFTER_SITE` with
the f1bba44 site first. Both modules use its HTML, CSS and agent library.
[Raw timings and script hashes](reports/benchmarks/report-updates.json)
come from headless Chromium 156 at 1360 × 900. After three warmups,
24 paired batches alternated build order. Each batch averages three passes
per task. The setup query is excluded.

| Task | Median ms per input | p95 ms per input | Links created in one warm pass |
| --- | ---: | ---: | ---: |
| Type dashboard | 1.539 → 0.880 | 1.944 → 1.567 | 139 → 0 |
| Delete to empty | 1.344 → 0.793 | 2.856 → 1.281 | 133 → 0 |
| Equivalent spelling | 0.783 → 0.258 | 1.808 → 0.400 | 24 → 0 |
| Repeated misses | 0.383 → 0.279 | 0.642 → 0.608 | 0 → 0 |

Samples include synthetic input, agent metadata updates and forced layout.
They exclude paint, network and hardware events. The separate creation
audit compares ordered results and control state. New reports still
allocate on first match. Retention is bounded by report count for the
page lifetime. Uncompressed finder.js grew from 6,851 to 8,673 bytes.

## Theme reconciliation (#148)

Run `python3 scripts/bench_theme_restore.py` with a8c0a63 available.
[Samples and hashes](reports/benchmarks/theme-reconcile.json) use the #141
protocol on Chromium 156. Each build received 20,000 synthetic persisted
pageshow events per header. No DOM mutations occurred in either build.

| Header | Median µs per restore | p95 µs per restore |
| --- | ---: | ---: |
| Core | 4.8 → 4.8 | 16.8 → 19.2 |
| UI Kit | 5.2 → 4.8 | 12.8 → 10.4 |

The shared script grew from 3,384 to 4,427 bytes before compression.
The run overlapped browser tests. Treat the timings as a regression check
for an unchanged preference. They exclude storage failure handling,
network transfer, navigation, layout and paint.

## Gallery fields (#149)

Run `python3 scripts/bench_gallery_fields.py BEFORE_SITE AFTER_SITE`
with the 06717c3 build first. [Raw samples](reports/benchmarks/gallery-fields.json)
include generated file hashes. Chromium 156 ran four warmups and 40 paired
batches in alternating order with 20 operations each. Median and nearest-rank
p95 summarize batch means in microseconds.

| Synchronous work | Median before → after | p95 before → after |
| --- | ---: | ---: |
| Reset all 14 fields | 1,987.25 → 233.88 | 3,006.75 → 427.00 |
| Set quantity to 27 and dispatch input | 85.38 → 55.38 | 155.50 → 157.00 |

The timed reset follows a single quantity edit. Separate audits change all
14 controls and compare defaults and metadata before and after microtasks.
Observer callbacks, layout, paint and error rendering are outside the timer.
The reset uses one full binding refresh in place of 14. Quantity p95 rose
slightly in this run. The uncompressed module grew from 6,376 to 9,672 bytes.

## Formatted code paste (#150)

Run `python3 scripts/bench_code_paste.py BEFORE_SITE AFTER_SITE` with
59697c3 first. [Raw batches and fixture hashes](reports/benchmarks/code-paste.json)
cover Chromium 156, four warmups and 40 paired batches of 20 synthetic
pastes per case and build. Each paste replaces a fully selected sample.
The harness checks caret, selection, value, event count and agent metadata
outside the timer. No code contents appear in the results.

| Payload | Median µs per dispatch | p95 µs per dispatch |
| --- | ---: | ---: |
| Six digits with separators | 71.25 → 66.625 | 167.75 → 182 |
| Same plus 16,384 trailing digits | 109.375 → 78.625 | 224 → 169 |

The percentiles summarize batch means. The short case has a higher p95.
The new filter stops at capacity. Reading the clipboard payload or scanning
a long prefix without digits can still scale with input size. The timer
includes synchronous input handling and excludes system clipboard access,
deferred observers, layout and paint. The uncompressed fields.js module
grew from 9,672 to 10,904 bytes.

## Portable verification code input (#151)

Run `python3 scripts/bench_otp.py _site`. [Raw batches and source hashes](reports/benchmarks/otp-input.json)
cover Chromium 156. After four warmups, each of 30 batches measured 500
calls per inspection mode in alternating order. A separate workload
measured 50 mount and destroy cycles per batch.

| Operation | Median µs | p95 µs |
| --- | ---: | ---: |
| Inspect focused field | 3.88 | 13.06 |
| Inspect including bounds and computed colors | 9.275 | 31.54 |
| Mount and destroy | 187.60 | 436.20 |

These are percentiles of batch means with clean layout. Imports, checks,
deferred observers and paint are excluded. The group contains 24,252
bytes of uncompressed source. The example archive including the license
and host is 11,563 bytes. The [registry measurement](reports/benchmarks/platform-registry.json)
covers 12 groups and 13 views. This establishes a browser baseline only.

## Editing the masked input (#152)

Run `python3 scripts/bench_otp_edits.py BEFORE_SITE AFTER_SITE` with
7ff2aeb first. [Raw batches and source hashes](reports/benchmarks/otp-edits.json)
cover Chromium 156. After four warmups, 40 paired batches alternate build
and task order. Each batch repeats each sequence 20 times. The table
shows median and p95 across batch means in microseconds per edit.

| Required field | Median before → after | p95 before → after |
| --- | ---: | ---: |
| Enter six digits | 297.79 → 295.33 | 436.50 → 411.38 |
| Type and erase after a required error | 295.19 → 289.73 | 481.73 → 399.65 |

Time includes assigning the focused input, dispatching a synthetic event
and a microtask checkpoint. Checks run outside the timer. No forced
layout, paint or hardware keyboard timing. Treat the small median
differences as inconclusive. The new implementation avoids rescanning
the input on every edit after the capture listener updated it. The
uncompressed module grew from 5,208 to 6,229 bytes with lifecycle guards.

### Split panel resizing (#153)

Run `python3 scripts/bench_split.py _site` on a fresh build. See
[raw samples](reports/benchmarks/split-resize.json). On Linux x86-64
with headless Chromium 156, the 900 CSS px host ran four warmups then
40 paired batches in alternating order. Each batch times 62 calls to
`setRatio` with an immediate panel width read. Cycling 30–60% twice
took 535.24 µs median and 797.18 µs p95 per call across batch means.
Repeating 45% took 4.64 µs and 10.65 µs respectively. A separate audit
found five DOM mutations per change and zero for repeated values.
These workloads have different effects. The numbers include synchronous
layout and exclude deferred observers, painting and device input latency.

For #154 and #155 the published run was taken after the other suites
finished. A concurrent run produced 631.01 µs median and 1,205.16 µs
p95 for changes. At a414cee the recorded figures were 544.27 µs and
626.05 µs. The new isolated run has a higher p95. These single runs do
not establish a speedup or a regression. The functional touch check uses
Chromium emulation and reports no latency estimate.

### Range input processing (#156 and #157)

```sh
tmp=$(mktemp -d)
git show 990462d:ui-kit/scales.js > "$tmp/scales.js"
python3 scripts/bench_range_input.py "$tmp/scales.js"
```

[Raw results](reports/benchmarks/range-input.json) include source hashes.
The harness checks the baseline digest and shares current CSS and agent.js
between variants. Headless Chromium 156 on Linux x86-64 ran four warmups
and 40 paired batches of 200 events. Build order alternates each batch
and case order every two batches. Values are µs per event across batch
means. The p95 uses nearest rank.

| Input | 990462d median | #157 median | 990462d p95 | #157 p95 |
|---|---:|---:|---:|---:|
| Change both handles in turn | 86.38 | 47.98 | 135.15 | 97.95 |
| Repeat the same values | 59.36 | 20.10 | 113.40 | 46.27 |

The timed loop assigns native values, dispatches synthetic bubbling
input events and includes callbacks and microtask checkpoints. It excludes
layout reads, paint and device input. A separate audit counted six versus
five subtree mutation records per changed value and three versus zero for
repeats. There were 200 change callbacks and zero repeat callbacks per
variant in that audit. Uncompressed scales.js grew from 5,807 to 10,873
bytes including gestures, reset routing and ID-based agent methods.

The #157 run compares both implementations in the same session. The earlier
#156 baseline was 57.05 µs for changes and 42.01 µs for repeats. Host timing
varied, so do not infer a #156 to #157 regression from separate runs.
The fixture excludes the example histogram and does not call inspect or
setValue. The offline price filter ZIP is 13,626 bytes. The complete
[registry](reports/benchmarks/platform-registry.json) describes 13 groups
and 14 views, at 6,829 bytes with local gzip level 9.

### Rating changes (#158)

```sh
tmp=$(mktemp -d)
git show 55d16f9:ui-kit/scales.js > "$tmp/scales.js"
python3 scripts/bench_rating.py "$tmp/scales.js"
```

[Raw paired samples](reports/benchmarks/rating-input.json) include the
pinned baseline and shared source hashes. Headless Chromium 156 on Linux
x86-64 alternated build order over four warmups and 40 paired batches of
200 events. The fixture checks a radio and dispatches a synthetic change
in the sequence 1, 2, 3, 5, 4. Time includes callbacks, synchronous agent
updates and microtask checkpoints. It excludes pointer delivery, forced
layout, paint, the example histogram and direct agent API calls.

| Build | Median µs/event | p95 µs/event | scales.js bytes |
|---|---:|---:|---:|
| 55d16f9 | 93.10 | 127.90 | 10,873 |
| #158 | 64.33 | 121.17 | 13,509 |

The statistics summarize batch means, including nearest-rank p95. The
candidate reuses radio metadata published during event capture. A separate
audit observed 200 callbacks and 1,520 mutation records on each build.
The rating ZIP is 14,600 bytes. The shared scales module also increased
the range example ZIP to 14,788 bytes. The platform registry now lists
14 portable groups and 15 views at 6,864 bytes compressed with gzip -9.

### Browser-delivered rating selections (#159)

```sh
tmp=$(mktemp -d)
git archive 17dd4b2 ui-kit | tar -xf - -C "$tmp"
python3 scripts/bench_rating_delivery.py "$tmp/ui-kit"
```

[Main run](reports/benchmarks/rating-delivery.json) and
[pilot](reports/benchmarks/rating-delivery-pilot.json) include source
hashes. Headless Chromium 156 on Linux x86-64 used isolated contexts.
The main run warmed up each method for 20 selections and recorded 300
per build. Order alternates and reverses at each ten-selection cycle,
so each destination receives both orders equally often.

| Interaction | 17dd4b2 median | #159 median | 17dd4b2 p95 | #159 p95 |
|---|---:|---:|---:|---:|
| Mouse | 455 µs | 365 µs | 1,420 µs | 945 µs |
| Arrow keys | 452.5 µs | 317.5 µs | 2,335 µs | 1,915 µs |

Each sample sums document capture-to-bubble intervals for three trusted
radio events, click, input and change. Each selection fired one callback.
The p95 uses nearest rank across individual sums. The fixture checks focus,
selected metadata, IDs and output outside timing. It excludes physical input
latency, pointer and key dispatch, event gaps, deferred work, the public
example histogram and paint. The #158 synthetic benchmark has a different
workload and should be reproduced from 17dd4b2.

In the 100-selection pilot with ten warmups, mouse median moved from
410 to 335 µs but p95 rose from 950 to 1,230 µs. Keyboard median moved
from 397.5 to 352.5 µs and p95 from 900 to 825 µs. Tail improvements
were not consistent. Uncompressed agent.js grew from 10,555 to 13,160
bytes. The rating ZIP grew from 14,600 to 15,388 bytes. All portable
groups include agent.js.

## Portable modules (#160)

Run python3 scripts/bench_kit_payload.py OLD/ui NEW/ui on fresh docs
builds from a8bb94a and #160. The script pins the earlier registry and
checks manifests, imports, stylesheet order and archive contents. See
reports/benchmarks/kit-payload.json. Across 14 separate downloads ZIP bytes
fell from 219,969 to 210,036. Rating went from 15,388 to 13,915 and range
from 15,576 to 14,268. Each remaining archive saved 596 bytes. Per-file
gzip totals fell from 175,651 to 165,536 bytes. These sums count shared
files once per group and do not predict loading time. The two scales
examples each require an additional JavaScript module.

Run python3 scripts/bench_rating_delivery.py OLD/ui-kit for rating-modules.json.
Use the harness at a8bb94a to reproduce the earlier #159 comparison.
For 300 trusted selections per input per build after 20 warmups, mouse
median/p95 in µs moved from 325/1025 to 325/1105, arrows from 310/895
to 315/960. Both tails worsened in this run. This measures three event
intervals in headless Chromium, excluding physical input and paint.

## Module requests during navigation (#161)

Run python3 scripts/bench_scale_cache.py COMBINED SPLIT CURRENT using
built site roots for a8bb94a, 39221ea and #161. Historical Pages commits
4d06569 and 2b725b5 supply the first two roots. See scale-cache.json in
reports/benchmarks. Each starting route and build gets a new Chromium
context. Open, repeat, switch pages, then upgrade to #161 on the original
route for each earlier build. Only JavaScript has a one-hour freshness
lifetime. Match full URLs to hashed content, compare GETs with resource
timing and count uncompressed module body bytes on cache misses. The
browser transferSize estimate includes overhead and is reported separately.

First rating visit used 19,583 bytes and price filter 20,626 vs 26,780
each in the combined build. Each cold visit requires three requests vs
two. Repeat visits required zero module GETs. Switching pages required
one additional control (6,014 bytes for rating or 7,057 for range), for
26,640 bytes across both. Upgrading from #160 requested only that control.
Each entry grew 20 bytes for history consistency. These counts exclude
HTML, CSS, other scripts and CDN behavior and cannot establish latency.

## Restored theme after session writes recover (#162)

Run python3 scripts/bench_theme_restore.py on this revision with 49dfc1e
available locally. See reports/benchmarks/theme-history.json. Reproduce
the earlier theme-reconcile.json comparison using the script at 49dfc1e.
Four browser sessions each use four warmup batches and 20 measured batches
of 250 synthetic persisted pageshow events per header per build. Measure
unchanged dark preference with an observer active. No DOM mutations were
recorded. Core median/p95 batch means went from 3.6/11.2 to 4.4/14.8 µs
per event. UI Kit went from 5.2/18.0 to 5.8/18.4 µs. The script grew from
4,427 to 4,828 bytes. This correctness fix costs space and both medians
rose in this run. These samples exclude navigation, painting and storage
failure. See TESTING.md for actual browser history behavior.

## Saved, tab-only and memory-only themes (#163)

Run python3 scripts/bench_theme_restore.py at #163 with 3809c23 available
for the baseline. See reports/benchmarks/theme-paths.json. To regenerate
theme-history.json use the script at 3809c23. Four fresh Chromium sessions
alternate build order, then each paired batch reverses the order. Each
header runs local, session, then memory in that order. Each case uses
four warmups and 20 samples of 250 synthetic persisted pageshow events per
session. Timing includes event dispatch, storage reads and header repair
checks with a DOM observer active. Failures are injected only while setting
up the fallback, then removed. Both fallbacks restore dark over saved light.
No DOM mutation records were observed during unchanged batches.

| Header | Storage | Before median / p95 µs | After median / p95 µs |
| --- | --- | --- | --- |
| Core | Persistent | 4.0 / 6.8 | 4.8 / 15.2 |
| Core | Session | 4.4 / 10.0 | 4.4 / 9.6 |
| Core | Memory | 4.4 / 13.6 | 4.0 / 14.0 |
| Kit | Persistent | 4.4 / 11.2 | 4.0 / 10.8 |
| Kit | Session | 4.4 / 8.8 | 4.0 / 8.8 |
| Kit | Memory | 4.0 / 12.8 | 3.2 / 6.8 |

These are batch means, excluding navigation and paint. The core path
now checks disabled metadata too. The shared script grew 437 bytes.
An earlier prototype parsed session choices twice and built JSON strings
on each event. Its core persistent median went from 4.0 to 3.6 µs,
unlike this run. Shared-host noise and different implementations limit
comparisons. Do not use these results to predict real Back latency.

## Saved report navigation (#164)

Run python3 scripts/bench_saved_reports.py --site-dir _site for a fresh
measurement. The saved-reports.json sample used the candidate before its
own chart was inserted, with an HTML hash for provenance. Chromium 156
at 1360 × 900 alternated two warm pages with zero and 12 links. Each
page ran four warmups and 30 batches of ten synthetic open/close pairs.
Median and nearest-rank p95 of batch means were 1.27/2.69 ms empty and
2.78/5.34 ms full. Includes a microtask checkpoint and forced layout
after each click. Excludes first construction, writes to storage, paint,
navigation and input delivery. These are list-size comparisons only.

Run python3 scripts/bench_report_share.py OLD_SITE _site against the
b89d5ab build to repeat saved-share.json. Both builds copied all 30
targets per viewport without history mutations. Click to mock clipboard
median/p95 moved from 0.3/0.4 to 0.3/0.6 ms at 1360 px and from 0.3/2.2
to 0.4/0.8 ms at 390 px. No clipboard I/O or paint included. Finder JS
grew from 8,673 to 15,154 bytes and CSS from 3,556 to 5,879 uncompressed.
Both assets are local to the performance page.

### Measurement menu and platform preview payload (#166, #167)

In headless Linux Chromium 156 at 1360 × 900, scripts/bench_report_combo.py
alternated typing rating (2 matches) and clearing (73 matches) in the open
UI Kit menu. Four warmup batches preceded 30 measured batches of 10 pairs.
Median batch means were 2.155 ms filtering and 4.055 ms clearing. Combined
median was 3.12 ms per input and p95 was 4.755 ms. See
reports/benchmarks/report-combo.json for samples and the pre-publication
page digest. Includes synthetic dispatch, microtasks and forced layout.
Excludes initial opening, typing delay, paint, navigation and device costs.

The 20 scalar WASM reference PNGs total 368,659 bytes on disk across all
five guides. They share versioned URLs and request lazy loading. This is
an asset inventory, not a measured page transfer or a native benchmark.
Recount with wc -c docs/previews/*.png after regeneration.

### Saved row retention (#165)

Headless Linux Chromium 156 at 1360 × 900. Run bench_saved_edits.py with
the extracted Pages site as --baseline and the candidate as --candidate.
Each comparison alternated the order of two arms, used 4 warmups and
30 paired fresh documents, and timed one opening followed by 10 cycles
removing and saving the final report in a list of 12. Each cycle restores
exactly the input order. Samples include synthetic clicks, microtasks and
forced layout. They exclude navigation, checks, paint, physical input and
cross-tab delivery. Count direct list children separately with an observer.

| Baseline | Operation | Median before / after (ms) | p95 before / after (ms) | Faster pairs |
| --- | --- | --- | --- | --- |
| 11ff2b0 | First opening | 3.85 / 3.85 | 6.80 / 7.90 | 14/30 |
| 11ff2b0 | Remove + save | 3.845 / 1.175 | 7.72 / 3.55 | 30/30 |
| bd8c073 | First opening | 4.30 / 4.55 | 9.50 / 12.00 | 15/30 |
| bd8c073 | Remove + save | 4.555 / 1.445 | 19.50 / 4.60 | 29/30 |

Direct row removals and additions each fell from 23 to 1 per cycle.
All arms created 12 rows initially. First opening shows no reliable gain
and higher observed p95 in both runs. Use saved-edits.json for the immediate
parent comparison and saved-edits-164.json for the older baseline, which
includes intervening changes. The timed build used the parent page before
inserting these charts and before a read-error notice adjustment. No read
failures were injected in timing runs. saved-warm-165.json records a separate
bench_saved_reports.py run on the updated page. Median warm open/close
times were 1.13 ms empty and 1.99 ms full. All files are in reports/benchmarks.

### Saved panel first opening (#168)

Headless Linux Chromium 156, 1360 × 900, reduced motion. Compare each
candidate against Pages afa5d8f (source aa8af67) on the same host. The
measured page preceded publication of these new charts. Only the finder
assets and their HTML pins differed in each pair. Each arm had 4 warmups
and 30 fresh documents per fixture with alternating order. The first click
includes event dispatch, a microtask checkpoint and forced layout. It
excludes page loading, paint, hardware input and live benchmark startup.

| Build and workload | Median before / after (ms) | p95 before / after (ms) | Faster pairs |
| --- | --- | --- | --- |
| Single scan, empty | 3.55 / 2.60 | 12.50 / 12.50 | 18/30 |
| Single scan, 12 | 4.45 / 4.90 | 12.70 / 18.60 | 15/30 |
| Single scan with CSS, empty | 3.50 / 3.50 | 18.10 / 9.10 | 16/30 |
| Single scan with CSS, 12 | 5.60 / 5.25 | 15.70 / 17.90 | 15/30 |
| Repeat with CSS, 12 | 5.85 / 5.40 | 15.90 / 15.30 | 17/30 |
| Repeat with CSS, remove and save | 2.33 / 1.925 | 6.81 / 5.63 | 16/30 |

The repeat used bench_saved_edits.py with 10 edit cycles after opening
each fresh document. Each cycle still added one row and removed one.
The first-open p95 for twelve rows varied in direction. No consistent
tail reduction is established. In the main CSS run the median went from
7.1 to 7.7 ms with the baseline first and 5.3 to 4.9 ms in reverse order.
Do not compare candidates across runs without accounting for their different
baselines. Short samples on this host cannot predict device latency.

Under reports/benchmarks, saved-open-scan.json records the intermediate
JavaScript-only trial. saved-open.json includes the paired layout changes.
saved-open-edits.json is the repeat. CSS hashes for the initial trials
were attached from the measured builds after verifying HTML and JS hashes.
saved-profile-{before,scan,after}.json are separate instrumented 12-sample
runs. In the baseline, scroll_and_return includes a forced layout. With
the update, remaining_layout captures that deferred work. The single
metadata pass is included in disclosure. Never add phase medians.

## UIKit adapter on Linux (#169)

Run `build/release/bench_ios_account` for the portable C input path.
[Raw nanoseconds](reports/benchmarks/ios-account.json) cover 101 batches
of 2,048 pairs each after 10 warmups on Linux x86-64. Inserting ş then
deleting it took 33.03 ns per pair at the median and 229.57 ns at p95.
Next followed by activating email took 45.50 ns and 235.51 ns respectively.
These percentiles describe batch averages. Scheduling noise was high.
They exclude UIKit, keyboard events, pixels and presentation. Use device
traces for interaction latency.

## Integration check after OPT-12 and #169

In Linux Chromium 156, compare release 6104029 (A) to 7fdc6aa (B) using
scripts/bench_dashboard_pairs.py with the two GSAP-enabled WASM directories.
Each browser alternates the order within a visit. Discard four warmups and
take the median of visit medians. Each block checks 96 dashboard redraws,
eight create/destroy cycles and 32,768 idle steps. No device timing is involved.

| Chromium SIMD128 | Redraw µs A → B | Lifecycle µs A → B | Idle ns A → B |
| --- | --- | --- | --- |
| [6 visits × 8 blocks](reports/benchmarks/dashboard-opt12-shared.json) | 368.49 → 397.40 | 1,250 → 1,166 | 172 → 176 |
| [10 visits × 16 blocks, taskset -c 4](reports/benchmarks/dashboard-opt12-pinned.json) | 407.81 → 393.49 | 1,219 → 1,228 | 152 → 163 |

Concurrent browser tests and shared CPU scheduling contributed noise.
The pinned run split redraw wins five each. Neither run establishes a
reliable speedup. The dashboard does not isolate shadow spans. The scalar
and SIMD128 GSAP modules at 7fdc6aa occupy 282,775 and 290,605 bytes respectively
(−21 and +1,045). All 20 catalog frames matched across both variants.

The subsequent rounding correction at a8b07ee raised each module by
278 bytes to 283,053 and 290,883 bytes. The 20 frames still match.
The timing rows above describe the earlier pair only.

## OPT-13 integration (#171)

Compared with a493cb0, the GSAP scalar module stayed at 283,053 bytes
and SIMD128 increased by 1,028 bytes to 291,911. The isolated AVX-512
mask correction left the generated GCC assembly unchanged with Release
flags, LTO and debug info disabled. This verifies code generation for
that compiler configuration. No Simulator speedup was measured.

## Glyph final-row guard integration (#172)

[Raw paired dashboard samples](reports/benchmarks/dashboard-glyph-tail.json)
compare the 8de8ef5 and 575732a GSAP-enabled SIMD128 modules in Chromium
on Linux. Use `taskset -c 4 python3 scripts/bench_dashboard_pairs.py OLD NEW
--pairs 10 --blocks 16` with the two WASM directories. Four warmup blocks
precede 16 alternating recorded blocks per visit. Medians of visit medians
were 255.99 to 256.77 µs per redraw, 918.75 to 893.75 µs per lifecycle
and 131.99 to 126.65 ns per idle step. The redraw difference is small
compared to run-to-run variation. This measures the shared renderer after
the final-row pointer change in c26bb36. It does not time UIKit or the PNG
capture. Scalar and SIMD128 GSAP modules shrank by 24 and 13 bytes.

[Second paired run](reports/benchmarks/dashboard-opt14.json) used the
same protocol, comparing 8de8ef5 with d5473b7 after the concurrent
OPT-14 integration. Redraw medians were 296.35 and 301.04 µs, lifecycle
medians 1,059.38 and 1,021.87 µs, and idle medians 139.62 and 140.38 ns.
The last two visits were slower for both versions. Compare only within
a run. The GSAP scalar and SIMD128 modules now use 285,346 and 296,447
bytes. The 20 catalog previews and four Linux form renders were unchanged.

## Dashboard after OPT-15 (#172)

[First run](reports/benchmarks/dashboard-opt15.json) and
[repeat](reports/benchmarks/dashboard-opt15-repeat.json) compare 8de8ef5
with 203fef4 using the same alternating 10-visit protocol. The first run
overlapped guide tests. Redraw medians went from 356.51 to 262.50 µs.
The repeat without those tests measured 352.34 to 267.19 µs (24.2% lower),
1,181.25 to 971.88 µs per lifecycle and 160.22 to 165.56 ns per idle step.
All ten repeat visits favored the new build for redraws. The shared host
remained noisy. This comparison spans several revisions. It does not
isolate OPT-15 or establish device latency. GSAP scalar and SIMD128
modules grew to 290,296 and 302,639 bytes.

### Native guide gallery downloads (#173)

[Raw Chromium measurements](reports/benchmarks/native-previews.json)
from scripts/bench_native_previews.py on the Linux guide, 1280 × 800,
Chromium 156.0.8078.79. One fresh local context per saved theme and
build, HTTP caching disabled by routing. Values include all completed
nonempty HTTP bodies after content decoding, excluding headers. Full
includes initial and forces every lazy image to decode. Switch counts
only additional bytes after that forced load.

| Build and saved theme | Initial bytes | Full bytes | Wrong previews out of 20 | Switch bytes |
| --- | ---: | ---: | ---: | ---: |
| 39369c4 light | 189,976 | 501,739 | 20 | 0 |
| 39369c4 dark | 189,976 | 501,739 | 0 | 0 |
| #173 light | 193,599 | 497,345 | 0 | 368,659 |
| #173 dark | 194,869 | 506,632 | 0 | 359,372 |

The old guide always showed dark images. Both new sessions loaded four
previews initially and only the selected theme. The new script and
markup add one request and 4,893 bytes outside the PNGs. Full light
PNGs save 9,287 bytes compared with dark. The switch cost reflects all
20 previews being eager in the test. Ordinary scrolling can defer work.
These are loading costs for documentation. They measure neither device
rendering nor frame latency.

### Offline catalog check (#174)

[Raw process times](reports/benchmarks/native-catalog-check.json) for
`python3 -BS scripts/test_native_catalog.py` on a tracked-only archive.
Linux x86-64, shared EPYC 9V74, CPython 3.12.14. After a setup check and
one warmup, 11 fresh processes took a median 561.916 ms (390.469–722.577)
during concurrent release checks. Includes Python startup, five pages,
115 cards, 40 file checks and negative fixtures. Excludes checkout,
runner startup, browser and WASM rebuild. Use as a local cost estimate.

### X11 account focus and server readback (#175)

[Raw per-transition nanoseconds](reports/benchmarks/account-x11.json)
from `python3 scripts/bench_account_x11.py`. Linux x86-64, shared EPYC
9V74, GCC 14.2 release-gsap, scale 1, mapped 390 × 640 software window
on Xvfb 1024 × 768 × 24. Each of three new sessions ran dark then
light. Each theme had four warmups and 32 measured Tab / Shift+Tab
transitions, alternating password and email. Pooled results per theme
use the median and nearest-rank p95.

| Theme | Samples | Median | p95 |
| --- | ---: | ---: | ---: |
| Dark | 96 | 7.02 ms | 38.99 ms |
| Light | 96 | 4.82 ms | 20.33 ms |

Timing starts before sending a synthetic key and ends after XSync,
frame processing and polling XGetImage until all 249,600 server RGB
pixels match the software buffer. This includes test overhead. It
excludes physical input and monitor scanout. Fixed theme order and
shared CPU scheduling preclude attributing the difference to colors.

### Six-state Wayland readback (#176)

[Raw comparisons and tool digests](reports/benchmarks/account-wayland-parity.json)
from Linux x86-64 release-gsap, Sway 1.10.1, wlroots 0.18.2 headless
pixman, grim 1.4.0, wtype 0.4 and Pillow 13.0.0. Measure each empty
form state once per theme at scale 1, 390 × 640. No warmup or speed
ranking. Each matched the #175 X11 reference in every RGB channel.

| State | Dark readbacks | Light readbacks | Different pixels across both themes |
| --- | ---: | ---: | ---: |
| Email | 1 | 1 | 0 |
| Password | 1 | 2 | 0 |
| Validation | 2 | 2 | 0 |

All 1,497,600 final pixels matched. Three of six transitions required
a repeat readback in this run. The JSON verification times include
subprocesses, polling and RGB comparison. The four keyboard steps
include an intentional 120 ms wtype wait. Do not compare these times
with the #175 X11 measurements. This test excludes hardware keyboards,
GPU acceleration and monitor scanout.

### Win32 account repeat and embedded X11 control (#177, #178)

[Raw samples and capture hashes](reports/benchmarks/account-gdi.json).
MinGW-w64 GCC 14 POSIX, win64-mingw-gsap Release on Linux x86-64,
Wine 10.0 and private 1360 × 900 × 24 Xvfb. One run per size, 12
warmups then 102 synthetic Tab transitions. Nearest-rank p95. The
measurement includes queue dispatch, rendering and GDI submission.
Capture, GDI readback, physical keys and monitor scanout are excluded.

| Client size | Median | p95 |
| --- | ---: | ---: |
| 390 × 640 | 1.73 ms | 5.87 ms |
| 1120 × 760 | 4.80 ms | 14.96 ms |

Both medians exceed the earlier 0.81 and 1.78 ms. The shared CPU had
concurrent build and verification jobs and the samples were unpaired.
Do not infer a regression or improvement without an interleaved control.

The six 390 × 640 opaque frames matched GDI and the X11 embedded-font
control exactly. System text in #175 differed by 5,842 pixels per email
or password frame and 7,578 per validation frame. Total 38,524 across
1,497,600 RGB pixels. This compares text configurations as a whole.
The Linux release-gsap account executable measured 250,280 bytes by
default and 244,424 bytes with system fonts disabled, excluding shared
libraries. Glyph coverage changes with the build option.

## Win32 focus and pixel conversion (#179)

[Historical pairs](reports/benchmarks/win32-history.json) compare a9162ca
with a70af99. The newer build won 7/8 and 8/8 pairs at the sizes below.
The slowdown suggested by #177 under different load with GSAP enabled did
not recur in this GSAP-off control. The cause remains uncertain.
The [pilot](reports/benchmarks/win32-pilot.json) predates the final paint
recovery changes. Use the [final pairs](reports/benchmarks/win32-paired.json)
for the comparison against a70af99.

MinGW-w64 GCC 14 POSIX Release, Wine 10, shared Linux EPYC 9V74, Xvfb
1360 × 900 × 24 on CPU 3, executable on CPU 2. Eight alternating process
pairs with 12 warmups and 102 measured synthetic Tab transitions per size
per process. Timing starts before PostMessageW and ends on return from
the frame step. Focus checks follow the timer. Pooled medians and nearest
rank p95 cover 816 samples per build per size.

| Client | Median ms before → after | p95 ms before → after | Range of paired median savings, ms |
|---|---:|---:|---:|
| 390 × 640 | 0.9987 → 0.6405 | 4.9208 → 1.8470 | 0.028–0.918 |
| 1120 × 760 | 2.5559 → 1.2922 | 8.8043 → 3.3617 | 0.586–2.272 |

The ranges describe eight observations each. Host contention can move
individual pairs considerably. These figures end at GDI submission and
cannot predict physical input latency, scanout or native Windows performance.

[Linux CPU control](reports/benchmarks/win32-rows.csv) uses GCC 14 at -O3
on CPU 2. Each case alternates order over 12 warmups and 102 measured
pairs and compares every output byte. Median microseconds for the previous
full conversion and the new comparison plus conversion follow.

| Client | Identical | Middle 80 rows changed | All rows changed |
|---|---:|---:|---:|
| 390 × 640 | 109.3 → 41.4 | 102.3 → 50.2 | 125.6 → 34.2 |
| 1120 × 760 | 542.6 → 229.4 | 450.4 → 237.6 | 440.0 → 150.8 |

Dense input exits the boundary scans immediately. Identical input scans every
pixel but saves a GDI call. This synthetic loop excludes drawing and GDI.
See [TESTING.md](TESTING.md) for commands.

## Saved panel ownership and confirmation (#168, #180, #181)

[Long repeat](reports/benchmarks/saved-long.json) used the archived #165 and
#168 sites on a shared host. In 120 pairs p95 went from 22.3 to 15.8 ms for
twelve reports and from 10.1 to 11.7 ms when empty. This run included other
host activity and compares archived sites with different report content.

[Matched toolbar trial](reports/benchmarks/saved-wall.json) used Chromium
156 on Linux at 1360 × 900, reduced motion, CPU affinity 1–4, 40 pairs per
fixture after four warmups. The 9968aef HTML differed only in version and
integrity pins for the two finder assets. Both arms start closed and empty
of row nodes. Each fresh document times one synthetic click until layout.
Tests check every agent action, link and current target outside the timer.

| Saved reports | Median ms before → after | Nearest-rank p95 ms before → after |
|---|---:|---:|
| 0 | 3.05 → 3.30 | 7.10 → 6.30 |
| 12 | 6.15 → 4.60 | 13.70 → 9.80 |

Twelve-row p95 with baseline first was 13.7 → 7.8 ms, with candidate first
12.4 → 13.1 ms. Twenty samples per order give little tail precision.
These observations cannot establish a stable reduction under load.

[Edit trial](reports/benchmarks/saved-guard-edits.json) measured 30 pairs
with ten remove/restore cycles per sample. First-open median fell 4.50 →
4.05 ms but p95 rose 10.10 → 14.00 ms. Edit median rose 1.60 → 2.05 ms
and p95 rose 3.92 → 6.45 ms. Retain the correctness checks. Isolate the
CSS and ownership changes in another paired study before attributing cost.

[Separate Chromium trace](reports/benchmarks/saved-thread.json) recorded
30 pairs per fixture. The twelve-row renderer thread median went 4.868 →
5.161 ms and traced elapsed median 4.880 → 5.301 ms. Across the 120 traced
intervals, 15 renderer durations exceeded elapsed durations. Independent
clock readings and marker overhead limit interpretation. Do not subtract
these readings to infer scheduling costs or use them to claim CPU savings.

## Incremental WebAssembly revision check (#182)

[Raw nanoseconds](reports/benchmarks/web-revision.json) for 40 paired
unchanged revision checks on Linux x86-64, pinned to CPU 2 after four
warmup pairs. Alternate execution order. Each process reads Git HEAD
and leaves a matching stamp untouched. The isolated Python 3.12 prototype
used pathlib, subprocess and a hexadecimal revision check. The shipped
CMake script uses the native CMAKE_COMMAND executable and file(CONFIGURE).
Both output files matched after every pair.

| Check | Median ms | Nearest-rank p95 ms |
|---|---:|---:|
| Python prototype with -IS | 62.91 | 128.49 |
| Native CMake script | 14.24 | 26.03 |

CMake was faster in 40 of 40 pairs. This measures process startup and
stamp checking only. The old configure-only implementation omitted this
per-build check. The result does not imply a faster full compilation.

## Replaying the Dialog and Accordion comparisons (#183)

The historical results in #69, #72 and #75 remain the timing reference.
Use the [short replay commands](TESTING.md#historical-matrix-replay-183)
to check the workload before running the full sessions. Pass
`--historical-pair` to either preparation script to supply the original
base and candidate automatically. Omit the manual candidate copy in that
case. Use `--merged` separately for the #75 experiment.

Chromium 156.0.8078.79 on Linux completed 12 Dialog page trials and 24
each for the pre-merge and merged Accordion matrices at 390 and 1360 px.
All 84 scalar and 84 SIMD128 frame comparisons matched between the two
Dialog releases. Eight of 24 pre-merge trials reproduced the old adapter's
DOM-only focus behavior. The other 16 and all 24 merged trials reflected
the redirected focus in C. These are correctness observations. The short
protocol has too few sessions to estimate performance differences.

### Native guide viewer (#184, #185)

Linux guide in Chromium 156 at 1280 × 800. One fresh context per theme.
The decoded Button thumbnail was in view before timing. Each cell below
gives elapsed milliseconds from a synthetic click. Layout forces a geometry
read. Decode includes layout and ends when image.decode resolves. Close
runs from the close click through the queued event and focus check.

| Theme | First decode | Repeat layout median | Repeat decode median | Repeat decode p95 | Close median |
| --- | ---: | ---: | ---: | ---: | ---: |
| Light | 21.2 | 7.5 | 11.5 | 30.8 | 8.3 |
| Dark | 46.8 | 7.0 | 12.8 | 28.8 | 9.55 |

Forty repeats per theme after the first open, nearest-rank p95. All 82
cycles restored focus without extra PNG GETs. These timings include
browser scheduling and exclude physical input and display presentation.
Opening an unseen image can require a request.

Against 7be1140, initial light/dark HTTP body totals went from
199,872/199,987 to 211,528/211,643 bytes, up 11,656 each. This includes
copy feedback and viewer markup, styles and scripts. The transfer run
disabled HTTP caching and counted decoded body bytes before pixel expansion.
Both builds made 11 initial requests with zero gallery images. Forced loading
decoded 20 correct images per theme. Toggling fetched 20 more plus three
account captures with unchanged byte totals.

[Raw timings](reports/benchmarks/native-viewer.json) ·
[Transfer counts](reports/benchmarks/native-viewer-transfer.json).
See TESTING.md for commands. The timing file hashes the measured working
build. Publishing changes the HTML revision label.

### Preview rotation (#186)

In Chromium 156 on the Android guide, five of ten viewport observations
in be21c92 clipped the toolbar. The largest overflow was 121 CSS pixels
at 844 × 390. Four observations lost focus inside the modal after resizing.
The new build had zero clipped toolbars and zero focus losses. All 100
landscape checks (20 previews on each of five guides) fit at 568 × 320.
These results cover browser geometry only.

The Linux guide initially transferred 1,157 more decoded body bytes
per theme. Both builds made 11 initial requests and zero initial gallery
requests at 1280 × 800. Reopening a decoded Button incurred no additional
PNG GETs. Using the #184 method, the candidate ran first and the previous
build ran second, each with one first open and 40 repeats per theme.

| Build | Theme | First decode ms | Repeat median ms | Repeat p95 ms |
| --- | --- | ---: | ---: | ---: |
| be21c92 | Light | 41.6 | 15.25 | 35.4 |
| Updated | Light | 49.8 | 12.30 | 24.5 |
| be21c92 | Dark | 28.7 | 14.15 | 21.4 |
| Updated | Dark | 53.9 | 14.60 | 30.6 |

The light median improved while both first opens and the dark tail were
slower in this run. Single sequential sessions cannot separate scheduling
effects from the code change. Follow up with interleaved fresh contexts.

[Viewport sequence](reports/benchmarks/viewer-resize.json) ·
[Body sizes](reports/benchmarks/viewer-resize-transfer.json) ·
[Previous timings](reports/benchmarks/viewer-resize-baseline.json) ·
[Updated timings](reports/benchmarks/viewer-resize-warm.json)

### Alternating Linux guide viewer sessions (#187)

Chromium 156 on Linux at 1280 × 800. Both series compare be21c92 (A)
with c742e63 (B) on the same predecoded Button PNG. Each theme has 12
pairs split evenly between AB and BA. Each fresh context contributes one
first open and ten repeats. The following times in ms run from synthetic
click through forced layout and image.decode. They exclude presentation.

| Follow-up | First median A / B | Repeat median A / B | Median paired repeat change B − A | Pooled repeat p95 A / B |
| --- | --- | --- | ---: | --- |
| Light | 33.30 / 31.80 | 17.90 / 17.38 | −3.20 | 59.0 / 35.3 |
| Dark | 35.10 / 29.55 | 15.82 / 15.95 | −2.15 | 47.6 / 66.0 |

Repeat medians summarize each session first. Paired changes subtract
within each round before taking the median, which can give a different
sign from subtracting the two overall medians. In dark mode the paired
first-open change was +8.35 ms in the pilot and −3.00 ms in the follow-up.
Dark repeat p95 increased in both runs, from 35.2 to 55.0 ms in the pilot.
The eight follow-up B repeats at or above 50 ms came from three sessions.
The 120 repeats per arm share browser contexts and a single browser
process. These tail estimates are sensitive to scheduling.

Dark follow-up repeat medians through synchronous close were 9.12 / 10.12 ms.
Through the queued close event they were 12.23 / 12.68 ms, including the
synchronous work. Both series restored focus and observed zero extra PNG
GETs across 1,056 cycles. The second run also checked DOM cleanup and
allowed two frames for delayed requests.

[First series](reports/benchmarks/viewer-pilot.json) ·
[Follow-up](reports/benchmarks/viewer-pairs.json) ·
[Four temporary variants](reports/benchmarks/viewer-factors.json)

Eight additional dark rounds rotated four configurations through all four
positions twice. Keeping both changes gave a repeat p95 of 31.0 ms, grid
only 30.2 ms, pre-open focus only 29.9 ms and neither 29.6 ms. Each value
uses 80 repeats. The unchanged B arm itself varied from 66.0 to 31.0 ms
across experiments. Neither factor reproduced the earlier gap reliably.
The trigger already had focus. Keep the mobile behavior and investigate
the time between forced layout and decode resolution separately.

### Catalog startup and first touch (#189)

Chromium 156, default motion, touch emulation at 568 × 320. Each cell
covers one attempt per platform guide, with five separate contexts.
Direct visits tap after load. Delayed visits hold back docs-app.js,
center the visible zoom button and tap the original coordinates after
the module arrives. Both modes require the Button viewer to open.

| Scenario | 54ee168 | Updated |
| --- | ---: | ---: |
| Direct visits | 4 / 5 | 5 / 5 |
| Delayed shared module | 0 / 5 | 5 / 5 |

In the original Linux direct trace, the touch started at screen Y 298
on the zoom button. Scroll Y changed from 4864 to 4891. The button top
moved from 263 to 236. The click at the same screen Y reached the card
link. On delayed visits, button document Y changed by 67–1461 CSS pixels
in the previous build and by zero in all five new checks. The delayed
case is a controlled race. These counts cannot estimate field failure
rates or physical device latency. [Raw events](reports/benchmarks/catalog-startup.json)

The shared docs-app.js shrank from 31,790 to 30,806 bytes. The Linux guide
at 1280 × 800 added 810 decoded body bytes overall in each theme. Initial
requests stayed at 11 with zero gallery downloads. All 20 forced previews
and theme switches retained the expected theme.
[Transfer samples](reports/benchmarks/catalog-startup-transfer.json)

### Post-layout viewer wait (#188)

[Raw durations and fixture hashes](reports/benchmarks/viewer-wait.json) ·
[Interactive report](https://olgunozoktas.github.io/gpui-c/performance/#viewer-wait)

Chromium 156, Linux guide, 1280 × 800. A is be21c92 and B is c742e63.
These are the historical #187 fixtures. The thumbnail was already decoded.
Both cycles opened the same modal and forced layout. In the control the
timed promise was thumbnail.decode(). The enlarged image was still decoded
and checked before closing. Primary measurements used four browser launches,
four contexts per launch and ten measured opens per target per context.
Medians below are medians of four context medians. Each p95 pools 40
repeats, so individual delays can change the tail substantially.

| Build | Theme | Viewer wait median / p95 ms | Thumbnail wait median / p95 ms | Viewer click to decode p95 ms | Viewer waits ≥16 ms by session |
| --- | --- | ---: | ---: | ---: | --- |
| A | Light | 3.800 / 9.5 | 3.700 / 12.0 | 27.3 | 1, 0, 0, 0 |
| B | Light | 3.425 / 9.8 | 3.875 / 9.8 | 23.0 | 1, 0, 0, 0 |
| A | Dark | 3.925 / 16.2 | 4.200 / 16.8 | 48.8 | 0, 1, 0, 2 |
| B | Dark | 4.150 / 12.5 | 4.500 / 9.7 | 28.5 | 1, 0, 0, 0 |

Dark viewer opens reaching 50 ms including layout numbered 0, 0, 0, 2
for A and 1, 0, 0, 0 for B. The earlier dark tail increase did not recur
with this alternating control. This experiment changed the cadence and
sample count. It does not establish a speedup.

Four further launches posted a message just after forced layout.
All five dark B viewer waits reaching 16 ms coincided with message waits
of at least 16 ms. Two of two slow B thumbnail controls did too. The
probe adds work and runs in separate sessions. It shows overlapping
delays without assigning them to CPU, GPU or a specific browser queue.
The production viewer does not wait on this benchmark's decode promise.
Across 704 cycles including warm-ups, no additional PNG GETs occurred
during observation, and focus returned to the opener.

### Text field gallery transfer (#190)

[Chromium 156 results](reports/benchmarks/field-views.json) at 1360 × 900.
Each cell counts PNG body bytes for a fresh context opened directly on
that platform with a saved theme. The test decodes all active images.
The last column counts additional gallery GETs when revisiting all five
tabs after visiting each once, within the same document and theme.

| Start | Images | Light bytes | Dark bytes | Revisit GETs |
| --- | ---: | ---: | ---: | ---: |
| Linux X11 | 3 | 56,703 | 56,818 | 0 |
| Windows under Wine | 3 | 50,705 | 51,386 | 0 |
| macOS desktop reference on Linux | 1 | 19,369 | 19,369 | 0 |
| Android phone-width reference on Linux | 1 | 17,041 | 17,041 | 0 |
| iOS Simulator | 2 | 62,153 | 64,840 | 0 |

No inactive gallery PNG or WASM was requested on entry. Loading all ten
images would sum to 205,971 light or 209,454 dark bytes. These sums are
derived from files. Counts exclude headers, scripts, styles and unrelated
images farther down the page. They measure transfer on loopback, without
estimating rendering latency or device performance.

### Keyboard visibility and section history (#191)

[Default-motion Chromium 156 replay](reports/benchmarks/field-history.json)
compares Pages ae8aaf7 with the field navigation changes at 320 × 480,
390 × 844, 568 × 320, 768 × 400 and 1360 × 900. Each viewport contributes
one scripted interaction sequence. Counts are functional checks.

| Check | Before | After |
| --- | ---: | ---: |
| Home places the full focused tab below the toolbar | 0/5 | 5/5 |
| Back returns focus to the selected tab | 0/5 | 5/5 |
| Back to API restores Windows after selecting iOS | 0/5 | 5/5 |
| Reload at API keeps Windows | 0/5 | 5/5 |

The gallery PNG replay from #190 matched all ten original transfer counts.
The uncompressed field script grew from 3,155 to 3,888 bytes and the
stylesheet from 2,624 to 2,878 bytes. These assets load on Text field only.

### OPT-18 package and dashboard screen (#192)

[Paired samples](reports/benchmarks/opt18-dashboard.json) compare GSAP-C
WASM builds from 01bacfe (A) and 7688a6e (B). Run
`python3 scripts/bench_dashboard_pairs.py A B --pairs 4 --blocks 6 --target simd128`
and repeat with scalar. Each target used four fresh Chromium processes,
alternating module order, with four warmup blocks and six measured blocks
per process. Each block has 96 animated 760 × 320 dashboard redraws,
eight mount/first-frame/destroy cycles and 32,768 idle steps. Below are
medians of the 24 block averages. The last column counts lower times for B.

| Target and operation | A | B | B lower |
| --- | ---: | ---: | ---: |
| Scalar redraw, µs | 377.60 | 399.48 | 12/24 |
| SIMD128 redraw, µs | 439.58 | 336.98 | 12/24 |
| Scalar lifecycle, µs | 1,406.25 | 1,293.75 | 15/24 |
| SIMD128 lifecycle, µs | 1,181.25 | 1,331.25 | 11/24 |
| Scalar idle, ns | 209.05 | 224.30 | 13/24 |
| SIMD128 idle, ns | 195.31 | 213.62 | 10/24 |

Other browser tests shared the host. Redraw wins split evenly in both
targets despite the differing medians. Repeat in isolation before using
these timings for a performance claim. This measures WASM entry points
without browser presentation. GSAP-C module sizes grew from 304,213 to
306,261 bytes for scalar and 317,829 to 319,786 for SIMD128. Plain builds
grew by the same 2,048 and 1,957 bytes. The 40 GSAP-C and 38 shared plain
frames matched the reference PNGs on each target.

### OPT-18 without concurrent browser tests (#193)

[Public chart](https://olgunozoktas.github.io/gpui-c/performance/#opt18-isolated)
and [raw trials](reports/benchmarks/opt18-isolated.json). The 760 × 320
GSAP-C dashboard ran in Linux Chromium 156.0.8078.79. A is 01bacfe from
Pages ae8aaf7. B is 7688a6e from Pages 92d35dc. Both packages passed
manifest and ABI verification. We ran scalar, SIMD128, SIMD128 B/B and
SIMD128 A/A sequentially without other browser tests on this shared host.

| Operation | A p50 | B p50 | A p95 | B p95 | Paired B/A | B faster visits | Load A / B first | Run A / B first |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Scalar redraw µs | 336.46 | 323.96 | 692.71 | 621.88 | 0.957 | 7/10 | 0.931 / 0.969 | 0.919 / 0.991 |
| SIMD128 redraw µs | 236.46 | 245.31 | 652.08 | 676.04 | 1.028 | 3/10 | 1.041 / 1.013 | 0.965 / 1.054 |
| Scalar lifecycle µs | 1181.25 | 1125.00 | 2337.50 | 2612.50 | 0.933 | 8/10 | 0.946 / 0.905 | 0.946 / 0.936 |
| SIMD128 lifecycle µs | 875.00 | 881.25 | 2250.00 | 3712.50 | 0.948 | 6/10 | 0.961 / 0.935 | 1.020 / 0.999 |
| Scalar idle ns | 161.74 | 173.95 | 415.04 | 360.11 | 1.025 | 4/10 | 1.035 / 0.983 | 1.036 / 1.016 |
| SIMD128 idle ns | 167.85 | 170.90 | 418.09 | 463.87 | 1.009 | 5/10 | 1.030 / 0.971 | 1.042 / 1.051 |

P50 is the median of 160 block averages and p95 the 152nd sorted average.
B/A is the median across ten visits of each visit’s median of 16 paired
block ratios. Below one favors B. Load columns split visits into groups
of five. Execution columns first split blocks by order within each visit.
The harness alternates load order per visit and execution order per block.
These blocks share one process per visit. See #192 for the operation counts
and included checks. Timing excludes display and GPU presentation.

SIMD128 redraw direction reversed between execution orders. Identical
module copies yielded ratios of 0.956 for A/A and 1.066 for B/B. The
control spread cautions against attributing the 2.8% difference to the
renderer. It is not a confidence interval. Scalar redraw direction also
changed from the concurrent run. Lifecycle p95 increased on both targets,
especially SIMD128. This warrants an isolated lifecycle trace before
altering the renderer. No speedup or slowdown is established by this run.

### Warm dashboard lifecycle (#194)

[Chart and stage breakdown](https://olgunozoktas.github.io/gpui-c/performance/#dashboard-lifecycle)
and [raw block totals](reports/benchmarks/dashboard-lifecycle.json).
Linux Chromium 156.0.8078.79 ran the #193 GSAP-C archives A (01bacfe)
and B (7688a6e) sequentially on a shared host without concurrent browser
tests. Each instance used 760 × 320 at scale 1. One dashboard per module
remained live while a second instance was repeatedly created, switched
to scene 1, stepped at 16 ms and destroyed. The public create call already
renders the default gallery. Module loading, presentation, the 96 active
redraws and the idle workload from #193 are outside this experiment.

Each of 48 fresh processes loaded two modules, alternated execution order
by block, discarded four warmups and measured 24 paired blocks of eight
cycles. Four visits per comparison alternate load order. Timed cycles
total 18,432 across both variants, both modes and three pairings. The
48-frame reference trace and sample first-frame hash 1304567737 matched.
Temporary instances before and after timing and the resident at teardown
reported zero last-frame allocations. This does not count mount allocations.

| Plain comparison | A p50 / p95 µs | B p50 / p95 µs | A/B trial ratio B ÷ A | A/A | B/B |
| --- | ---: | ---: | ---: | ---: | ---: |
| Scalar | 1318.75 / 4100 | 1187.50 / 3100 | 1.005 | 1.010 | 0.986 |
| SIMD128 | 775 / 1450 | 768.75 / 1987.50 | 1.005 | 1.011 | 1.070 |

Each percentile pools 96 block averages. P95 is sorted rank 92. Ratios
take the median of each visit’s 24 paired ratios, then the median across
visits. SIMD128 B p95 exceeded A in three visits out of four. Scalar B
p95 was lower in all four. The third scalar visit reached 15,087.5 µs
at p95 for A. The paired medians and identical-build controls give no
basis for attributing the tails to OPT-18.

| Traced stage medians in µs per cycle | Create | Select and step | Destroy | Gaps in slow blocks | Gaps overall |
| --- | ---: | ---: | ---: | ---: | ---: |
| Scalar A | 725 | 318.75 | 12.5 | 0/5 | 2/96 |
| Scalar B | 718.75 | 300 | 12.5 | 1/5 | 1/96 |
| SIMD128 A | 562.5 | 200 | 12.5 | 0/5 | 0/96 |
| SIMD128 B | 575 | 200 | 12.5 | 2/5 | 4/96 |

Traced visits used separate processes. Browser timer resolution was
100 µs in every visit. Stage totals are accumulated across eight cycles
before division. Destroy medians equal one tick per block. Creation was
the largest stage in 18 of the 20 blocks at or above their own traced
p95. A gap means at least 2 ms more elapsed than thread time between
Chromium marks around a whole block. Only three slow blocks crossed that
threshold. Thread time also exceeded elapsed time by at least 2 ms once
(13,692 µs on scalar B). The trace clocks can disagree and include
instrumentation. No scheduling cause can be inferred. The next experiment
in #195 targets the initial gallery draw while preserving the legacy ABI.

### Explicit dashboard mount (#195)

[Public comparison](https://olgunozoktas.github.io/gpui-c/performance/#scene-mount)
and [raw samples](reports/benchmarks/scene-mount.json). Linux Chromium
156.0.8078.79 compared the GSAP-C build 7688a6e (A, gallery first) with
9fa3507 (B, explicit scene 1). Each process kept one resident dashboard
per module while repeatedly creating a temporary 760 × 320 instance at
scale 1, stepping at 16 ms and destroying it. A selects the dashboard
after create. B selects during create. Modules are already instantiated.
The timings exclude network, compilation, canvas presentation and DOM work.

| Variant | A p50 → B p50 µs | A p95 → B p95 µs | Median paired B/A | A/A | B/B | B faster |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Scalar | 1106.25 → 606.25 | 2712.5 → 1612.5 | 0.537 | 0.983 | 0.971 | 6/6 visits |
| SIMD128 | 825 → 437.5 | 2425 → 1012.5 | 0.505 | 1.016 | 0.953 | 6/6 visits |

There were 36 sequential fresh processes including identical-module
controls. Each visit discarded four warmups and measured 24 alternating
pairs of eight cycles. The comparison ran first, second and third twice
each, alternating load order across visits. P50 is the median of 144
block averages per arm. P95 is the 137th sorted value. The paired ratio
is the median across six visits of each visit’s median of 24 ratios.
Time fell 46.3% for scalar and 49.5% for SIMD128 by that measure. Per-visit
ratios ranged from 0.518 to 0.548 and 0.400 to 0.578 respectively. These
results cover this workload on one shared host without other browser jobs.

The new entry point submitted one dashboard frame. The compatibility
test counted two submitted frames for the original loader against the
new binary. Both retained frame hash 1304567737 and zero last-frame
allocations in preflight and postflight checks. The reference trace
uses the legacy ABI. Tests of the new path compare actual pixels, state
and first callbacks separately. The additional exports increased each
raw WASM by 439 bytes, to 306,700 and 320,225 bytes for the GSAP builds
and 250,777 and 263,511 bytes without GSAP.

### Gallery focus placement (#196)

In Chromium at 390 × 950 CSS pixels on the scalar UI Kit docs route, six
focus attempts from scroll position zero with smooth scrolling left Reset
outside the viewport at focus and two animation frames later. With auto
scrolling all six placed its top at 455.97 px immediately and kept it there.
In a separate six-run keyboard pagination and click trace per mode, Reset
cleared selection every time. Rounded button top positions at pointer down
ranged from 456 to 912 px with smooth scrolling and stayed at 295 px with
auto. These observations measure focus placement. They cannot establish
the cause or frequency of the original missed reset.

### Native guide source filters (#197)

[Raw Chromium samples](reports/benchmarks/catalog-source.json) from
`python3 scripts/bench_catalog_source.py` on Linux x86-64. Each width
used a fresh Linux guide page with all preview images decoded. Five warm-up
cycles preceded 31 recorded cycles in fixed order. Each cell is the median
time in milliseconds from a synthetic click through a forced layout read.

| CSS width | All → WebAssembly (20) | WebAssembly → Native only (3) | Native only → All (23) |
| --- | ---: | ---: | ---: |
| 320 | 2.0 | 4.2 | 13.3 |
| 1360 | 2.5 | 5.4 | 14.8 |

Restoring the 20 preview cards took the longest. The shared host, fixed order
and geometry read limit comparisons. The timings exclude physical input,
network fetches, compositing and presentation. Compared with 7b9c7cc,
the Linux guide HTML grew by 2,163 bytes, shared catalog CSS by 964 and
preview JS by 701 before compression. No extra files are fetched.

### Restoring preview groups on the Linux guide (#198)

[Paired timings](reports/benchmarks/catalog-restore.json) ·
[Visibility and shifts](reports/benchmarks/catalog-restore-visibility.json) ·
[Performance chart](https://olgunozoktas.github.io/gpui-c/performance/#catalog-restore)

Chromium 156 on Linux x86-64 used one browser with a fresh context per
visit. A uses the 594ee05 stylesheet. B keeps the hidden groups' layout
trees with content-visibility in supporting engines (+608 CSS bytes).
Each width ran AB, AA, BA, BB, BA, AB in sequence, alternating widths
between pairs. Thumbnails were decoded before switching. The first
Native only → All transition is separate from 15 warm transitions per
visit. Times are medians across four comparative visits per arm, using
each visit's median for warm samples. B/A is the median paired ratio.

| Width | First A → B (ms) | Warm A → B (ms) | Warm B/A | Warm AA | Warm BB |
| --- | ---: | ---: | ---: | ---: | ---: |
| 320 | 12.85 → 2.60 | 8.65 → 3.00 | 0.280 | 0.387 | 0.839 |
| 1360 | 9.55 → 2.85 | 9.65 → 2.30 | 0.237 | 0.892 | 0.864 |

B took less synchronous time on all eight warm restoration pairs.
Identical-build controls are second/first and noisy, particularly at
320 px. These small samples cannot establish a universal speedup.
The reverse transition had mixed results. First hide at 1360 rose from
3.00 to 4.10 ms, while warm hide went from 2.75 to 2.35 ms.

The timer includes synthetic click dispatch, a computed color read
and a forced height read. These reads may share engine work. The warm
height read alone fell from 5.55 to 0.50 ms at 320 and 6.05 to 0.50 ms
at 1360. Readiness includes pending loads and decode. The subsequent
animation frame wait grew from 8.00 to 14.15 ms at 320 and 9.50 to 14.40 ms
at 1360. No claim about display latency follows from these measurements.
The earlier #197 benchmark performs three switches in one frame and uses
a different timer, so its values are not interchangeable with A.

Separate A/B/B/A visits used real browser input, normal lazy loading and
nine queries. All visible heading offsets and catalog heights matched
at each width. Initial thumbnail request counts were 5, 5 and 14 for
320, 390 and 1360 respectively. No extra requests occurred during the
native-only check. All 12 interaction CLS values were zero after excluding
recent input. The raw events still show expected movement. Full session
CLS ranged from 0 to 0.0641. A preliminary concurrent run saw 0.925 at
startup. Investigate startup independently under #199.

### Chart agent metadata (#200)

On the generated performance page, 47 shared chart links gained unique
static IDs and action metadata. Removing only these plot scopes, component
and anchor metadata from the same generated document reduced its size by
12,575 bytes raw and 980 bytes with Python gzip level 9. This estimates
markup cost, excluding response headers and transport compression settings.
No script or additional asset downloads are required to expose the metadata.

### Native guide startup (#199)

[Chart](https://olgunozoktas.github.io/gpui-c/performance/#guide-startup) ·
[Raw stage geometry, attributed shifts and asset hashes](reports/benchmarks/guide-startup.json)

Chromium 156 on Linux visited the direct #components fragment on five
guides. We tested Linux at two widths. Each combination used light with
reduced motion and dark with default motion, each cold then warm. Each
warm navigation used a new page in the same context with cached preview
JavaScript confirmed by Resource Timing. We ran A then B. These are
controlled cases, not independent estimates of theme or motion effects.

| First card document position change | Before (CSS px) | Reserved (CSS px) |
| --- | ---: | ---: |
| Android, 320 | 190 | 0 |
| iOS, 390 | 1,136 | 0 |
| macOS, 1360 | 146 | 0 |
| Windows, 390 | 1,602 | 0 |
| Linux, 320 | 1,429 | 0 |
| Linux, 1360 | 632 | 0 |

Both theme cases at each width yielded the same cold movement. The table
compares first and final document coordinates. On Linux at 320, the hero
changed that coordinate by 38 px and preview initialization by another
1,391 px. Offscreen movement and intentional fragment scrolling are
distinct from the layout shift score. In the recorded window, positive
scores occurred in 12/12 cold and 3/12 warm baseline visits versus 0/12
cold and 0/12 warm with reserved boxes. The largest observed score fell
from 0.982 to zero. No user input occurred during this probe.

The server delayed catalog CSS by 80 ms and docs JavaScript by 120 ms.
On cold visits it held back images and the preview controller, measured
before the hero loaded, after hero decode and after controller startup.
Each snapshot waited for system fonts and two frame callbacks. The
observer started at document creation and stopped after the last snapshot.
These results cover a142b1b and the #199 layout patch on that base, before
adding explicit link names and refreshing the renderer package in #201.
The system uses no network fonts. Later shifts and other engines remain
untested by this comparison.

The Linux guide preview budget check for #199 decoded 20 thumbnails in
each theme, 359,372 light and 368,659 dark PNG bytes. No wrong-theme
thumbnail was requested. The fully loaded guide grew by 1,543 decoded
body bytes for each theme against a142b1b. Initial completion counts
varied, so the comparison uses the complete set. The warm #198 source
switch smoke check on the layout patch measured a Native only → All
median of 1.5 ms at 320 px and 1.7 ms at 1360 px across 31 cycles.
This single run checks functionality. It cannot establish a speedup.

### Renderer package refresh (#201)

| WASM variant | 9fa3507 bytes | 27a32e2 bytes | Delta |
| --- | ---: | ---: | ---: |
| Scalar, GSAP | 306,700 | 307,918 | +1,218 |
| SIMD128, GSAP | 320,225 | 321,509 | +1,284 |
| Scalar, plain | 250,777 | 251,995 | +1,218 |
| SIMD128, plain | 263,511 | 264,795 | +1,284 |

All 40 regenerated catalog PNG files were byte-identical. The package
sizes are uncompressed. They do not measure renderer throughput. The
historical scene mount chart remains pinned to its original modules.

### Live benchmark bar precision (#202)

For a maximum of 10.243, multiplying by 100 before dividing can produce
99.99999999999999 percent. Normalizing first produces exactly 100 percent
for equal positive inputs and avoids intermediate overflow for a single
finite maximum. A controlled Chromium test checks both ties, a 50 percent
bar and a 25 percent bar against Number.MAX_VALUE. Only SVG widths
changed. Input samples, units, summary statistics and downloads are unchanged.

### Wide WebAssembly redraws (#203)

See [the four charts](https://olgunozoktas.github.io/gpui-c/performance/#wide-redraw)
and reports/benchmarks/wide-{opt19,direct}.json. Chromium 156 on Linux,
GSAP in both arms. Scalar and SIMD128 use separate processes. Each visit
loads six scenes in forward or reverse order, with fresh module instances
per case. AB, AA, BA, BB, BA, AB, BB, AA gives four cross-build visits
and four controls per target. Each pair stores left and right block times
in rounded microseconds. Alternate the first slot, discard two warmups,
take the median of eight B/A ratios per visit then the median across the
four cross-build visits. For controls use right/left. All eight frames
per block advance by 16 simulated ms. Time includes input, JS, stepping
and the last-frame allocation counter. Compare full RGBA and ordered
accessibility IDs at mount and every block boundary outside timing.

| GSAP release | Scalar bytes | SIMD128 bytes | 1440 table scalar ratio | SIMD128 ratio |
|---|---:|---:|---:|---:|
| 9fa3507 | 306700 | 320225 | baseline | baseline |
| 27a32e2 | 307918 | 321509 | 1.336 | 1.302 |
| 5e8498e | 306788 | 320611 | 0.795 | 0.844 |

Each ratio compares to the preceding row in a separate run. OPT-19
required a cache, width ≥1024 and at least 3 remaining commands on a full
redraw or 16 on a partial redraw. We did not count eligible tiles.
Direct writes reduced median time across all eight eligible-width
cases. The 1023 scalar dashboard rose to 1.28× in the second run (#206).
Controls fluctuate substantially. These are whole-build observations on
one host, excluding presentation, with no inference about AVX-512 or GPUs.

The isolated scalar repeat (#206, wide-repeat.json) ran only 1023×720
dashboard in 16 fresh Chromium processes. Reverse the eight-visit sequence,
then replay it forward. After two warmups use 32 measured blocks grouped
into consecutive phases of eight. Median paired ratios were 0.973, 0.987,
0.968 and 1.137. The first phase did not reproduce the original slowdown.
The final phase was slower in six of eight cross-build visits. Same-build
right/left ratios across all phases spanned 0.76–1.26. These controls
give context, not confidence intervals. Phase boundaries do not identify
JIT tier changes. Keep the 1023 case in future experiments.

### Saved action identity (#207, #168)

[Combined measurements](reports/benchmarks/saved-identity.json) from
headless Chromium 156 on Linux, 1360×900, reduced motion, CPUs 1–4.
Comparing Pages a433d96 with fixture 5158b69 holds CSS and page content
fixed apart from the finder module reference. Alternate which build
runs first, discard four warmups, and time synthetic input through
microtasks and forced layout. Navigation, paint and physical input are
excluded. Nearest-rank p95 is sensitive to a few slow visits.

| Workload | Pairs | Median before → after (ms) | p95 before → after (ms) |
|---|---:|---:|---:|
| First open, empty | 40 | 4.10 → 5.25 | 14.00 → 12.50 |
| First open, twelve | 40 | 5.35 → 5.95 | 11.60 → 18.00 |
| First open, separate edit trial | 30 | 6.00 → 6.00 | 19.10 → 10.60 |
| Remove and restore, ten cycles averaged | 30 | 5.41 → 5.01 | 12.41 → 12.01 |

The full first-open p95 was 16.9 → 38.9 ms with the original script
first and 9.8 → 13.4 ms in the opposite order. The separate edit trial
reversed the direction. That trial still added 12 rows on first open
and replaced one per remove/restore cycle. There is no stable tail
improvement here. The identity fix is retained for correctness.

In 20 original-vs-original pairs the empty p95 went from 12.9 to 11.1 ms
and the full p95 from 11.0 to 17.3 ms. This variation is comparable to
the matched change. Separate 12-sample profiles measured median remaining
layout at 4.6 → 3.8 ms and dispatch plus target detection at 0.75 → 0.95 ms.
They include probes and their phase medians cannot be added.

In the separate 30-pair comparison with archived #165 (afa5d8f), the full
first-open median went from 4.75 to 5.85 ms and p95 from 12.3 to 20.3 ms.
Edit-cycle median went from 1.605 to 4.81 ms and p95 from 6.68 to 12.04 ms.
This comparison spans different page sizes, scripts and styles. It does
not isolate the cost of checking toolbar actions.
