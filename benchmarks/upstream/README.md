# Direct GPUI workloads

The Rust binary links [Zed's published gpui 0.3.0](https://crates.io/crates/gpui/0.3.0), [source revision 531fd5d](https://github.com/zed-industries/gpui/tree/531fd5df2f7fb9c6f8406f885c5254dfa5755ba9/crates/gpui). Cargo.lock pins the registry checksums. Default window-system features are off. The C binary links the actual GPUI-C static library. The older standalone Rust kernels are a separate historical experiment.

From the repository root on Linux, with GCC 14+, CMake, Ninja, the project's native prerequisites, Python 3.11+, taskset and stable Rust installed:

```sh
python3 benchmarks/upstream/compare.py --rounds 8
python3 benchmarks/upstream/test_compare.py
```

The first command writes build/release-native/upstream.json. Use --cpu 2 to choose the published logical CPU if available, and --out reports/benchmarks/upstream.json to refresh the published data. The second command checks the committed sample set and failure cases without timing. Each execution starts fresh processes, alternates which implementation runs first and pins both to the same logical CPU. GCC uses the release-native preset (-O3, native CPU and loop unrolling), the C driver uses -O3 -march=native, and Cargo uses release with -C target-cpu=native. No timing includes compilation, process startup or printing.

For each of eight rounds, run 40 deterministic samples per scenario in each language, exclude the first eight from timing statistics and take the median of the remaining 32. Compare medians across rounds. A win counts a lower round median. Nanoseconds for all samples, including warmups, and a common vector of checksums are in the [report](../../reports/benchmarks/upstream.json). Shared cloud timings can vary. Small values are time for a whole trace, not frame latency.

## Scope

- **Open** creates a 50,000-row log with 24 px heights, moves to an initial offset, reads the top anchor and destroys the list. GPUI uses ListState::new with zero rows and reset_with_uniform_height to avoid double construction. C uses gpui_vlist_init.
- **Wheel and jump** each reset an existing list and apply 512 signed scroll_by deltas. Wheel reverses partway through. Jump spans the document. The top row and intra-row offset are observed after every move. Inputs stay within the 960 px viewport's scroll limits, so no bottom clamp is needed in GPUI.
- **Restore** applies 512 row anchors and reads back the pixel offset through ListState::scroll_px_offset_for_scrollbar or the C list state. Python checks all four list workloads independently against row arithmetic. C caches a uniform stride until the first height change. ListState uses a general-purpose SumTree. These results do not characterize GPUI's separate uniform_list widget or variable-height rendering.
- **Editor hover** builds 706 rectangles and checks the full hit stack at 16 pointer positions using GPUI Bounds::contains and GPUI-C SIMD hit testing. Half-pixel samples avoid disagreement over inclusive edges. Checksums include nested targets in order. Event routing and handlers are excluded.
- **Dashboard** allocates and finalizes a fresh 1280 × 720 scene with 769 quads. GPUI tracks overlap, records paint operations and sorts primitives. C uses a pre-sized arena, retains insertion order and counts batches. Compare the count and an order-independent checksum of finished bounds. This does not establish equivalent colors, draw order or pixels.

The benchmarks exercise CPU-side public APIs. They exclude text shaping, window creation, GPU rendering, compositing and presentation. They do not predict Zed editor FPS.
