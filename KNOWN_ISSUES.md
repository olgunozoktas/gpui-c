# GPUI-C Known Issues & Explicit Limitations

1. **Vulkan Backend (`src/renderer/vk_renderer.c`) is Runtime-Probe Only**:
   - `gpui_vulkan_is_available()` dynamically probes `libvulkan.so.1` and real Vulkan devices, but a GPU Vulkan draw command-buffer/swapchain renderer is not yet implemented.
   - `GPUI_BACKEND_AUTO` selects `GPUI_BACKEND_SOFTWARE_SIMD` and reports it honestly; explicit `GPUI_BACKEND_VULKAN` requests return `nullptr`.
2. **`olgunozoktas/antt-polyglot` Inaccessible**:
   - Private repository returned HTTP 403 (`Resource not accessible by integration`). All AnTT checks are recorded as **NOT RUN (Blocked)** in `ANTT_RESULTS.md`.
3. **Platform Coverage Tested in VM**:
   - All automated builds and tests were executed on **Linux x86_64** (`GCC 13.3.0`, `Clang 18.1.3`).
   - `platform_x11.c` compiles and links against `libX11` cleanly, but interactive X11 presentation was not executed in this headless container.
   - Wayland, Windows (`VirtualAlloc`/Win32/D3D12), macOS (AppKit/Metal), ARM64 NEON, and WebAssembly SIMD128 are not yet implemented or tested on target hardware.
4. **10,000+ Full-Screen Quads on Software Renderer**:
   - 2-pass CSR tile binning reduced 1080p 10K-quad full redraw from 51.04 ms to **12.19 ms median (13.97 ms P99)** — meeting 60 Hz (16.67 ms), but still exceeding 120–360 Hz budgets until a GPU backend is implemented.
5. **1M-Line Piece Table Initial Split Tail Latency**:
   - Median insert+delete is `0.08 µs` (`P99 = 3.04 µs`), while splitting the single contiguous 1M-line original buffer (~30 MB) exhibits a `2.93 ms` max tail due to counting newlines across the shorter half. A tree-indexed piece table with chunked newline counts is planned for v0.2.0.
6. **Hardware PMU Counters & Physical Display Latency**:
   - Virtualized Linux container lacks hardware PMU access (`perf stat` hardware events) and physical high-refresh displays; micro-architectural cache/branch behavior was measured via Valgrind Cachegrind instead.
7. **Clang-Tidy C11 Annex K Diagnostics**:
   - `clang-tidy` flags standard `memset`/`memcpy` calls with `clang-analyzer-security.insecureAPI.DeprecatedOrUnsafeBufferHandling` suggesting `memset_s`/`memcpy_s`, which are not provided by glibc on Linux.
8. **`cmake/gpui-c.pc.in` Static `Libs.private`**:
   - Lists standard optional dependency libraries (`-lfreetype -lharfbuzz -lfribidi -lfontconfig -lpng16 -lX11`); builds that intentionally disable optional features via CMake options should regenerate `Libs.private` dynamically in a future release.
