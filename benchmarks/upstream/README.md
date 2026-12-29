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

## Linux desktop suite

The optional Cargo feature `desktop` enables Zed's gpui_platform 0.3.0 X11 and bench-support APIs. Install the native prerequisites plus Xvfb, xauth, DejaVu Sans Mono, Vulkan 1.3 headers, loader and tools, Mesa lavapipe, xkbcommon-x11, fontconfig, FreeType, HarfBuzz and FriBidi development packages. Use a private X server with no window manager. From the repository root:

```sh
bash benchmarks/upstream/desktop.sh
unset WAYLAND_DISPLAY
export WGPU_BACKEND=vulkan LP_NUM_THREADS=2
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json  # adjust to your installed ICD
xvfb-run -a -s "-screen 0 1280x800x24 -nolisten tcp -noreset" \
  python3 benchmarks/upstream/desktop.py --rounds 8 --out reports/benchmarks/desktop.json
python3 benchmarks/upstream/test_desktop.py
```

The runner requires one visible Vulkan adapter. Use a hardware ICD for a separate hardware run and retain its adapter metadata. The published Mesa CPU run cannot predict discrete GPU throughput. Both executables can use the same CPU set. Each round uses fresh processes and alternates the first implementation. The reported value is the median of round medians. A win is a strictly smaller round median. The raw JSON stores nanoseconds and KiB.

- **Rendering** starts with a finished 640 × 480 scene of 96 changing bars over black and ends with a CPU-owned RGBA8 image. Zed uses its headless wgpu renderer. C uses either a reusable Vulkan 1.3 offscreen surface or the SIMD software renderer, including an explicit output copy. The optional gpui_vk_offscreen target supports opaque, integral, square-cornered solid rectangles only. It is separate from the window renderer. Each path emits 40 complete images for byte comparison before timing. Timed runs also compare per-frame checksums outside the clock. Eight warmups leave 32 samples. Device initialization, scene construction and presentation are excluded. A separate pass test submits one frame at a time without image readback. C brackets dynamic rendering with Vulkan timestamps. GPUI reports summed pass durations through render_scene and take_gpu_stats, which can also collect pipeline statistics. The adapter must support timestamp queries. Driver timings on a software adapter still measure CPU work.
- **Window** measures three fresh processes per round from a flushed start marker immediately before the public open call to X11 MapNotify and first observed cyan center pixel. An independent client checks title, size and visibility, polling with a 100 µs sleep. Both use wall time on one host. Application startup is excluded. X11 connection and renderer setup can happen at different phases. GPUI-C presents software pixels and GPUI uses its platform pipeline. These are Xvfb observations, excluding monitor refresh and physical input latency.
- **Text** shapes 64 prebuilt 53-byte ASCII code lines at 16 px with a warm DejaVu Sans Mono font. Repeat uses one line, change replaces every line and scroll advances by one line. Each workload discards eight batches and measures 32. GPUI uses WindowTextSystem::shape_line with one style and no window frame lifecycle. C uses gpui_text_shape with HarfBuzz, FreeType and atlas lookups. Cache policies and decoration work differ. Separate checks compare glyph counts and ID hashes, recording widths independently because positioning can differ. No text pixels are compared.
- **Memory** reads the Anonymous field of Linux smaps_rollup before and after creating a live uniform-height list and probing 512 anchors, after warming with 256 rows. Each size has its own process. The delta includes allocator effects. It excludes the application baseline, shared mappings and VRAM. ListState and gpui_vlist are the same structures used in the CPU suite.
