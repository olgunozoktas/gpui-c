# GPUI-C

![Release stage — Alpha](docs/charts/alpha.svg)

[UI Kit docs and examples](https://olgunozoktas.github.io/gpui-c/ui/) · [Copyable UI Kit source](https://github.com/olgunozoktas/gpui-c-ui)
[Native account example](https://olgunozoktas.github.io/gpui-c/components/field/) · [Short windows](https://olgunozoktas.github.io/gpui-c/components/field/#short-windows) · [Turkish input](https://olgunozoktas.github.io/gpui-c/components/field/#portable-edits) · [macOS input checks](https://olgunozoktas.github.io/gpui-c/platforms/macos/) · [Android APK build](https://olgunozoktas.github.io/gpui-c/platforms/android/) · [C and RS comparison](https://olgunozoktas.github.io/gpui-c/platforms/design/) · [C source](examples/account.c) · [Measurements](BENCHMARKS.md#native-account-example)
[Performance lab](https://olgunozoktas.github.io/gpui-c/performance/) · [Run in your browser](https://olgunozoktas.github.io/gpui-c/performance/#bench-live) · [UI Kit measurements](https://olgunozoktas.github.io/gpui-c/performance/#bench-kit)
[One million uniform rows](https://olgunozoktas.github.io/gpui-c/performance/#uniform) · [Method and costs](BENCHMARKS.md#uniform-lists-88) · [Allocator trial](https://olgunozoktas.github.io/gpui-c/performance/#remount)
[Dashboard idle costs](https://olgunozoktas.github.io/gpui-c/performance/#dashboard-idle) · [Controls and limits](BENCHMARKS.md#dashboard-idle-89-90)
[Active redraw trials](https://olgunozoktas.github.io/gpui-c/performance/#tile-rows) · [Tile workloads](BENCHMARKS.md#wasm-tile-rows-91-92)


GPUI-C is in **alpha**. APIs, component contracts and layouts may change between revisions. Pin a tested revision before integrating.

**GPUI-C** is a high-performance, data-oriented, cross-platform native & WebAssembly GUI framework written in **ISO C23**, clean-room redesigned after [Zed GPUI](https://github.com/zed-industries/gpui) and [GPUI-Kit](https://github.com/longbridge/gpui-kit) — with **zero Node.js**, **zero steady-state heap allocations**, optional pinned **GSAP-C** animation integration, and **116 verified AnTT Polyglot v2.1.1 obligations across core and pinned GSAP-C kernels**.

**Live Interactive Docs & WASM SIMD128 Playground:** https://olgunozoktas.github.io/gpui-c/

---

## Architecture Pipeline

```mermaid
flowchart LR
    A["Events & Input<br/>X11 · Wayland · Win32 · AppKit · UIKit · Android · Web"] --> B["Reactive Graph & Entities<br/>Generational Handles · 0 Steady Allocs"]
    B --> C["SoA Incremental Layout<br/>Flexbox + Grid · 3.78 µs 1-Node Edit (EPYC native)"]
    C --> D["Scene Graph & Optional GSAP-C<br/>Idle-Frame Sleep · Dirty Rects"]
    D --> E["2-Pass CSR Tile SIMD Renderer<br/>AVX-512 · AVX2 · ARM64 NEON · WASM128"]
    E --> F["Framebuffer / Present<br/>360 Hz P99 Budget · Bit-Exact Parity"]
```

---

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

## Native performance against standalone Rust reference kernels

One AMD EPYC 9V74 thread, GCC 14.2 and rustc 1.101, both targeting the host CPU. Median of eight round medians. Each implementation ran first four times. The Rust code models individual workloads outside the Zed application.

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

The resize row measures a warm cache with fixed-size children. The Rust reference recomputes the tree. The height update compares a Fenwick tree with a flat prefix array. [Methods and WebAssembly results](BENCHMARKS.md) · [All rounds](reports/benchmarks/cloud-reference.txt)

---

## SIMD Speedup, Node-Free WASM Footprint & 360 Hz Frame Budget

![GPUI-C SIMD Speedup, WASM Footprint and 360Hz Frame Budget](docs/charts/simd_and_wasm.svg)

---

## Formal Verification & Multi-Platform Status

![GPUI-C Formal Verification and Multi-Platform Status](docs/charts/verification_matrix.svg)

---

## Highlights

- **Pure ISO C23 Core & Stable C ABI**: Warning-free (`-Werror`) under GCC 13 and Clang 18, C++20 header-compatible, `-fvisibility=hidden` with explicit `GPUI_API` exports.
- **Zero Steady-State Heap Allocations**: Double-buffered virtual-memory frame arenas (`gpui_frame_arena_t`), power-of-two slab allocator (`2.39×` faster than glibc `malloc`/`free`), and `gpui_debug_allocator_t` asserting `0` steady-state frame allocations.
- **Runtime-Dispatched SIMD**: Isolated per-ISA translation units (`Scalar`, `SSE4.2`, `AVX2+FMA`, `AVX-512F/BW/VL`, `ARM64 NEON`, `WASM SIMD128`) with differential verification against scalar reference.
- **Native desktop, mobile and WebAssembly**. The Linux account demo runs on X11 and Wayland. For Wayland, install system xkbcommon development files, configure the release-gsap preset, build account_app and run `./build/release-gsap/account_app --wayland`. [Validation screenshot](docs/account-wayland.png). Windows x64 has an experimental `account_app.exe --win32` mode tested with Wine. [Windows preview](docs/account-win32.png). Redistribute the [font notice](src/text/ui_font.OFL.txt) with all binary builds. [Portable typography](https://olgunozoktas.github.io/gpui-c/components/text-engine/#portable-font) covers native hosts without system fonts. The Android alpha APK builds for arm64-v8a and x86_64 with NDK r27c. Try the [offline UIKit account form](https://olgunozoktas.github.io/gpui-c/platforms/ios/#account) on an iPhone or iPad simulator with Xcode. Physical Windows, AppKit, Android and iOS/iPadOS UIKit still need device sign-off. The separate [UI Kit](https://olgunozoktas.github.io/gpui-c/ui/) uses browser APIs.
- **Offline Supply Chain & Formal Proofs**: Pinned `deps/manifest.json` + SHA-256 verification (8/8 negative failure tests incl. tar traversal/symlink defense), **101/101** AnTT Polyglot v2.0.0 proofs, **8/8** TLA+/TLC specs, and **48/48** CBMC checks.

## Quick Start

```bash
# 1. Native Linux Release (with optional pinned GSAP-C, zero network)
GPUI_OFFLINE=1 ./scripts/prepare_deps.sh && ./scripts/verify_deps.sh
cmake --preset release-gsap && cmake --build --preset release-gsap --parallel
ctest --test-dir build/release-gsap --output-on-failure

# 2. All 6 Native + Node-Free WebAssembly Configs (Scalar + SIMD128, GSAP OFF/ON)
./scripts/build_all_6_configs.sh
cmake --build --preset web-scalar-gsap --target pages_package

# 3. Local Multi-Platform & Docker Dev Kit (zero Node.js, non-root, offline)
./tools/doctor.sh
./tools/verify.sh linux
docker compose run --rm native-test
docker compose run --rm desktop-test   # Xvfb X11 + Headless Weston Wayland
docker compose run --rm arm64-test     # ELF aarch64 + NEON (labeled QEMU)
docker compose run --rm web-test       # Node-free WASM + Pages verification
```

## Documentation & Reports

- **Verification Reports**: [`reports/RELEASE_REPORT.md`](reports/RELEASE_REPORT.md) · [`reports/NATIVE_PLATFORMS_REPORT.md`](reports/NATIVE_PLATFORMS_REPORT.md) · [`LOCAL_TESTING.md`](LOCAL_TESTING.md)
- **Architecture & Core**: [`ARCHITECTURE.md`](ARCHITECTURE.md) · [`FEATURE_PARITY.md`](FEATURE_PARITY.md) · [`API.md`](API.md) · [`ABI.md`](ABI.md) · [`MEMORY_MODEL.md`](MEMORY_MODEL.md) · [`RENDERING.md`](RENDERING.md)
- **Benchmarks & Formal**: [`BENCHMARKS.md`](BENCHMARKS.md) · [`PERFORMANCE.md`](PERFORMANCE.md) · [`FORMAL_VERIFICATION.md`](FORMAL_VERIFICATION.md) · [`ANTT_RESULTS.md`](ANTT_RESULTS.md) · [`docs/GSAP_INTEGRATION.md`](docs/GSAP_INTEGRATION.md)

## License

Apache License 2.0 (`LICENSE`). Optional `GSAP-C` dependency is MIT-licensed.

### UI Kit and agent contracts

[Open the live kit](https://olgunozoktas.github.io/gpui-c/ui-kit/) or
[use the optional local package](ui-kit/README.md). Every catalog scene
provides its ID, typed properties, actions and current public state on
the canvas. The core host exposes `instance.describe()` and
`instance.activate(id)` without the kit. See [component rules](AGENTS.md).

### Native control lookup

[Download the standalone header and example](https://olgunozoktas.github.io/gpui-c/agent-id/)
or copy [id_index.h](include/gpui/id_index.h) directly. No GPUI library,
allocator or dependencies beyond the standard C headers are required.
Run `bash scripts/test_id_index.sh` for isolated C99 and C++11 builds.

The [native API](include/gpui/agent.h) exposes each presented window's
indexed nodes and one revision of changes. Query on the UI thread.
Copy data before another frame. Use stable application-owned IDs
and expose only public labels. The fixed header holds 512 keys. Native windows
use the growing [id_map.h](include/gpui/id_map.h) and start with two 32-node
buffers. Reserve both with gpui_window_agent_reserve before a large workload.
See the [action guide and handoff](docs/HANDOFF.md) and
[portable adapter](https://github.com/olgunozoktas/gpui-c/tree/agent-id).
[Benchmarks and limitations](BENCHMARKS.md#native-control-lookup).

For native dialogs, call the following on the UI thread when the topmost
dialog changes and before drawing controls. Keep the same nonzero ID as
`gpui_kit_dialog_overlay` until the dialog stops blocking the background.

```c
gpui_window_agent_set_modal(win, blocking ? 900ULL : 0ULL);
```

A changed declaration cancels queued agent input. Repeating the same ID
preserves queued input. Step the window and inspect the resulting snapshot
before issuing another action. A missing matching overlay produces an
empty agent snapshot. The host owns pointer routing and focus restoration.
Without advance declaration, a late overlay cannot undo an earlier callback.
See the [animated dashboard](examples/animated_dashboard_scene.c).

For a stable custom-only tree, emit the first frame normally. In later
paint callbacks use the most recent snapshot revision and pass complete
replacement nodes sorted by their old positions. The caller tracks dirty
records. Use one patch per paint, with zero records to retain the tree.

```c
gpui_agent_snapshot_t prior;
if (stable && gpui_window_agent_snapshot(win, &prior) == GPUI_OK) {
    gpui_status_t result = gpui_window_agent_patch(win, prior.revision,
                                                   dirty_nodes, dirty_count);
    if (result != GPUI_OK) schedule_full_frame();
} else {
    emit_all_custom_nodes(win);
}
```

The scheduling and emission helpers above belong to the application.
Build updates against that same revision. For delayed work, retain the
original revision with the batch. To remove only a suffix, call
`gpui_window_agent_truncate(win, prior.revision, keep)` **instead** during
paint. The first `keep` records and all their parents must remain unchanged
and self-contained. The caller guarantees that property. Passing zero
clears the tree. Keeping every row retains the revision and previous delta.
For any consecutive interval, call
`gpui_window_agent_remove_range(win, prior.revision, first, count)`
once in paint. Positions are zero-based in that revision. Keep the same
finite values, bounds and parent links for every survivor. The caller
must ensure surviving children retain their parents. If deleting a row
moves later rows on screen, re-emit the full tree. Zero count at any
position through the end preserves the last revision and delta. For a
nonempty removal, changed indices cover every shifted record, starting
at `first`. [Range benchmark](BENCHMARKS.md#native-ordered-range-removal).

Use full emission for middle insertion, reordering, built-in
widgets and error recovery. Use only one mode per frame. Read the removed
IDs in their original order after presentation. The capacity remains
available for reuse. [Tail benchmark](BENCHMARKS.md#native-tail-removal).
[Measured tradeoffs](BENCHMARKS.md#sparse-updates-to-stable-custom-trees).

To extend a custom tree, call `gpui_window_agent_reserve(win, final_count)`
**outside paint** and check for success. Reserve can invalidate borrowed
arrays. Use a caller-owned batch and the revision against which it was
prepared. In paint, use this operation alone:

```c
gpui_status_t result = gpui_window_agent_append(win, base_revision, batch, count);
if (result != GPUI_OK) schedule_full_frame();
```

The prefix must be unchanged. Append copies the batch before returning.
Every ID must be unique within the batch and absent from the live tree.
An ID removed by a prior presentation can be reused. Only after successful
presentation do the new lookups and changed indices become visible.
Zero rows keep the previous delta. Insufficient room in the current bank
or spare workspace returns GPUI_ERR_CAPACITY_EXCEEDED. Recover a rejected
frame by emitting the full tree. [Measurements](BENCHMARKS.md#native-tail-append).

### Browser components

Try the [UI Kit gallery](https://olgunozoktas.github.io/gpui-c/ui-kit/) or
[import a standalone control](ui-kit/README.md#reusable-browser-components).
Tag input, multi-select, range slider, rating, segmented control and stepper
are HTML modules with keyboard controls and agent metadata. They run
independently of the native C and WASM renderers.

The [million-row WASM list](https://olgunozoktas.github.io/gpui-c/components/virtual-list/)
exposes a list and its visible rows. Use a decimal ID scoped to the mounted instance.

```js
const id = mirror.querySelector('[role="list"]').dataset.gpuiId
if (instance.scrollToRow(id, 800000)) {
  instance.stepNow(performance.now())
  const {firstRow, endRow} = instance.inspect(id).state
  console.log(firstRow, endRow) // zero-based, end excluded
}
```

Use `scrollBy(id, pixels)` for relative motion. Read `getProp("scroll")`
for the current double-precision offset. Inspection reports the last
painted frame. Row IDs remain stable when rows reappear. Offscreen IDs
cannot be inspected. HTML row positions are one-based.

### Consistent typography in compact Linux examples

Linux uses available system text libraries by default. To match the
[Win32 account gallery](https://olgunozoktas.github.io/gpui-c/platforms/windows/#account)
at 390 × 640 and scale 1, try the embedded font in a separate build.

```sh
cmake --preset release-gsap -B build/embedded -DGPUI_USE_SYSTEM_FONTS=OFF
cmake --build build/embedded --target account_app
```

This keeps X11, Wayland and PNG support when their dependencies are
available. The portable atlas has 121 characters and no system shaping.
For broader text coverage use the default ON. Include the
[font license](src/text/ui_font.OFL.txt) with both builds.
