# GPUI-C Performance Architecture & Targets

## 1. Frame Budget Targets vs. Measured Reality

Measured on dedicated Linux x86_64 host (`Intel(R) Xeon(R) CPU @ 2.00GHz`, 4 vCPUs, AVX-512F/BW/VL, GCC 13.3.0 `-O3 -DNDEBUG`, idle system). Full percentile distributions are in `BENCHMARKS.md` and `reports/benchmarks/after_optimization.txt`.

| Refresh Rate | Frame Budget | Workload | Measured Median | Measured P99 | Budget Status |
|---|---|---|---|---|---|
| **360 Hz** | **2.78 ms** | 1080p Full Redraw (1,000 quads, CSR SIMD SW) | **2.00 ms** | **2.38 ms** | **PASS (< 2.78 ms)** |
| **360 Hz** | **2.78 ms** | 1080p Dirty 128×128 Redraw (1,000 quads) | **0.078 ms** | **0.115 ms** | **PASS (24× headroom)** |
| **360 Hz** | **2.78 ms** | 4K Dirty 128×128 Redraw (1,000 quads) | **0.079 ms** | **0.116 ms** | **PASS (24× headroom)** |
| **360 Hz** | **2.78 ms** | 100,000-Node Full Flexbox Layout | **1.58 ms** | **1.82 ms** | **PASS (< 2.78 ms)** |
| **360 Hz** | **2.78 ms** | 100,000-Node Incremental 1-Node Layout | **0.011 ms** | **0.017 ms** | **PASS (160× headroom)** |
| **360 Hz** | **2.78 ms** | 1,000,000-Item Variable-Height VirtualList Scroll | **0.00083 ms** | **0.00136 ms** | **PASS (>2000× headroom)** |
| **360 Hz** | **2.78 ms** | 1280×720 Full Dashboard App (Widgets + HarfBuzz Text) | **2.76 ms** | N/A (single frame) | **PASS (< 2.78 ms)** |
| **60 Hz** | **16.67 ms** | 1080p Full Redraw (10,000 overlapping quads, SW) | **12.19 ms** | **13.97 ms** | **PASS @ 60 Hz** (needs GPU backend for 120+ Hz) |

## 2. Steady-State Memory & Idle Behavior
- **Steady-state heap allocations per frame**: `0` (`frame_allocs = 0`, `frame_bytes = 0` verified in `test_widgets_e2e` via `gpui_debug_allocator_t`).
- **Idle CPU behavior**: `gpui_window_step_frame` skips rendering completely when `!dirty` and reactive `epoch` is unchanged; `gpui_scheduler_sleep_until_event` blocks on a `CLOCK_MONOTONIC` condition variable (zero busy-wait polling).
- **Cache Efficiency (Valgrind Cachegrind on `dashboard_app`)**:
  - Instruction refs: `529,948,162` | **I1 miss rate: 0.02%** | **LLi miss rate: 0.00%**
  - Data refs: `156,939,766` | **D1 miss rate: 0.9%** | **LLd miss rate: 0.1%**
  - Branch mispredict rate: **1.1%** (`0.9%` conditional branches)

## 3. Known Performance Gaps & Bottlenecks
- **10,000+ Full-Screen Quads at 120–360 Hz**: The CPU SIMD software renderer achieves 12.19 ms median (P99 13.97 ms) on 10,000 full-screen quads at 1080p — meeting 60 Hz, but requiring a native GPU backend (Vulkan/Metal/D3D12) to hit 120–360 Hz under 10K+ full-screen overdraw.
- **1M-Line Piece Table Split Tail Latency**: Median insert+delete is `0.08 µs` (`P99 = 3.04 µs`), while the rare first split of the initial 1M-line contiguous piece has `max = 2.93 ms` (due to counting newlines across the shorter half of a ~30 MB buffer). A balanced red-black/B-tree piece index with chunked newline markers would eliminate this cliff.
- **Hardware Performance Counters (`perf stat`) & Real Display Latency**: This VM runs inside a virtualized hypervisor without PMU/hardware counter access or physical 60–360 Hz displays; CPU micro-architectural counters (`IPC`, `L1/L2/L3`, `branch-misses`) were profiled via Valgrind Cachegrind instead, and input-to-photon / multi-monitor / 4K-8K real GPU tests are honestly marked **NOT RUN** (no physical GPU/display in VM).
