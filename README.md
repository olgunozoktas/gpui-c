# GPUI-C

**GPUI-C** is a high-performance, data-oriented, cross-platform native & WebAssembly GUI framework written in **ISO C23**, clean-room redesigned after [Zed GPUI](https://github.com/zed-industries/gpui) and [GPUI-Kit](https://github.com/longbridge/gpui-kit) — with **zero Node.js**, **zero steady-state heap allocations**, optional pinned **GSAP-C** animation integration, and **101 kernel-proved AnTT Polyglot v2.0.0 obligations**.

**Live Interactive Docs & WASM SIMD128 Playground:** https://olgunozoktas.github.io/gpui-c/

---

## Architecture Pipeline

```mermaid
flowchart LR
    A["Events & Input<br/>X11 · Wayland · Win32 · AppKit · UIKit · Android · Web"] --> B["Reactive Graph & Entities<br/>Generational Handles · 0 Steady Allocs"]
    B --> C["SoA Incremental Layout<br/>Flexbox + Grid · 10.5 µs 1-Node Edit"]
    C --> D["Scene Graph & Optional GSAP-C<br/>Idle-Frame Sleep · Dirty Rects"]
    D --> E["2-Pass CSR Tile SIMD Renderer<br/>AVX-512 · AVX2 · ARM64 NEON · WASM128"]
    E --> F["Framebuffer / Present<br/>360 Hz P99 Budget · Bit-Exact Parity"]
```

---

## Head-to-Head Benchmarks: GPUI-C (ISO C23) vs. Zed GPUI (Rust)

![GPUI-C vs Zed GPUI Rust Benchmarks](docs/charts/benchmark_vs_rust.svg)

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
- **Native Desktop, Mobile & WebAssembly**: Linux X11 + Native Wayland (`xdg-shell`, bit-for-bit identical screenshots), Linux ARM64 NEON, Windows x64 Win32 (`mingw-w64` cross-compiled), macOS AppKit Universal 2, Android NDK (16 KB ELF page alignment), iOS/iPadOS UIKit XCFramework, and freestanding Node-free WebAssembly (`142 KB–207 KB`).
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
