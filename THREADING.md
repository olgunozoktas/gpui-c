# GPUI-C Threading, Concurrency & Memory Ordering

## 1. Threading Model
- **UI Thread (Single-Threaded Ownership)**: Window state, layout engine, text shaping/atlas, scene building, reactive graph flush, and widget rendering execute on the UI thread without locks, eliminating mutex contention on the critical 120–360 Hz render path.
- **Background Worker Pool (`gpui_scheduler_t`)**: Bounded worker thread pool (default 2 threads, capped at `GPUI_MAX_WORKERS`) executes off-thread async tasks (I/O, parsing, indexing) submitted via a lock-free bounded MPSC queue.
- **Event-Driven Idle Sleep**: When no events, animations, or dirty reactive epochs are pending, `gpui_scheduler_sleep_until_event` blocks on a `CLOCK_MONOTONIC` condition variable (`pthread_condattr_setclock`) rather than busy-spinning, achieving near-zero idle CPU usage.

## 2. Lock-Free Queues & Explicit C11/C23 Atomics

### SPSC Ring Buffer (`gpui_spsc_queue_t`, `src/core/collections.c`)
- **False-sharing prevention**: Producer (`tail`, `cached_head`) and consumer (`head`, `cached_tail`) state are isolated on separate `GPUI_CACHE_LINE_SIZE`-aligned cache lines.
- **Shadow cursor caching**: Producer caches `head` locally and only performs an atomic `memory_order_acquire` load when the local snapshot appears full; consumer symmetrically caches `tail`.
- **Memory ordering**:
  - Push writes slot payload then publishes `tail + 1` with `memory_order_release`.
  - Pop acquires `tail` with `memory_order_acquire`, reads slot payload, then publishes `head + 1` with `memory_order_release`.
  - `gpui_spsc_approx_len` loads `head` before `tail` (`memory_order_acquire`) and guards against concurrent wrap-around underflow.

### Bounded MPSC Ring Buffer (`gpui_mpsc_queue_t`, Vyukov Algorithm)
- Each ring cell (`mpsc_cell_t`) is aligned to `GPUI_CACHE_LINE_SIZE` (64 B on x86_64) to prevent cross-producer cache-line bouncing.
- Producers claim `enqueue_pos` via `atomic_compare_exchange_weak_explicit(..., memory_order_relaxed, memory_order_relaxed)` after observing `cell->seq == pos` (`memory_order_acquire`), write `cell->data`, and publish `cell->seq = pos + 1` with `memory_order_release`.
- Contended retries issue `GPUI_CPU_PAUSE()` (`_mm_pause()` on x86_64, `yield` on ARM64).
- Single consumer checks `cell->seq == pos + 1` (`memory_order_acquire`), reads `cell->data`, and recycles the cell by storing `cell->seq = pos + capacity` (`memory_order_release`).

## 3. Cancellation & Graceful Shutdown
- Tasks carry an atomic `cancelled` flag checked before dispatch; `gpui_scheduler_cancel` flips it with `memory_order_release`.
- `gpui_scheduler_request_shutdown` transitions the scheduler atomically, broadcasts the monotonic condition variable, drains/discards unexecuted work, and joins every worker thread cleanly (`gpui_scheduler_wait_idle` returns `GPUI_ERR_CANCELLED` if interrupted by shutdown).

## 4. Concurrency Verification
- Verified under **ThreadSanitizer (TSan)** (`build/tsan/test_concurrency` — 500K SPSC items + 4-producer MPSC stress + scheduler cancellation/shutdown): **0 data races**.
- Verified under **TLA+/TLC**: `specs/tla/SpscMpscQueue.tla` and `specs/tla/EventLoopScheduler.tla` (including temporal properties `StoppedIsTerminal`, `NoWorkAfterStop`, `ShutdownEventuallyStops`).
