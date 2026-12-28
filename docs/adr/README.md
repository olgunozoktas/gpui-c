# Architecture Decision Records

## ADR-001: ISO C23 Core with Opaque Generational Handles
- **Context**: Native GUI frameworks suffer from use-after-free bugs when callbacks outlive widgets or entities.
- **Decision**: All retained resources (`Entity`, `LayoutNode`, `Texture`, `Font`, `Window`, `Timer`) are addressed by 64-bit generational handles (`[32-bit index | 24-bit generation | 8-bit type tag]`, never `0`).
- **Alternatives**: Raw pointers (unsafe, UAF-prone), `Arc`-style atomic reference counting on every read (cache-line bouncing, cycle leaks).
- **Trade-offs**: +1 table lookup (~1–2 ns, L1 resident) per handle dereference; eliminates UAF/ABA across 16.7M reuses per slot and enables zero-overhead serialization and TLA+ model checking.

## ADR-002: Double-Buffered Frame Arenas + Virtual Memory Reservation
- **Context**: Immediate-mode element construction every frame causes heavy `malloc`/`free` churn and heap fragmentation.
- **Decision**: Per-frame transient allocations (element descriptors, prepaint state, scene primitives, command buffers) allocate from a `gpui_frame_arena_t` backed by virtual memory reservation (`mmap(PROT_NONE)` + lazy commit) with 64-byte cache-line alignment. Flipping frames resets the inactive buffer in `O(1)` (`offset = 0`).
- **Alternatives**: System `malloc`/jemalloc (higher variance, thread lock contention), single arena (cannot read previous frame's hitboxes during event dispatch).
- **Trade-offs**: Peak virtual address reservation is higher (not physical RSS); steady-state frame heap allocations drop to **0**.

## ADR-003: Structure-of-Arrays (SoA) Incremental Layout Engine
- **Context**: Recursive AoS layout trees cause pointer chasing and full-tree recomputation on minor state edits.
- **Decision**: Store layout nodes in contiguous SoA arrays indexed by dense `uint32_t` node IDs. Split hot layout geometry (`avail_w`, `avail_h`, `computed_rect`, `dirty_flags`) from cold style properties (`padding`, `margin`, `border`, `gap`, `align`). Cache last layout constraints per node; propagate `SUBTREE_DIRTY` bits upward on mutation so clean subtrees skip layout in `O(1)`.
- **Alternatives**: Direct Taffy-style AoS tree (poorer prefetching, more cache misses at 100K nodes).
- **Trade-offs**: Slightly more verbose index-based code; dramatically better spatial locality and single-node incremental update latency.

## ADR-004: Isolated Translation Units for Runtime SIMD Dispatch
- **Context**: Compiling the whole library with `-march=native` or `-mavx512f` crashes with `SIGILL` on older CPUs, while portable `-march=x86-64` misses 4x–16x SIMD speedups.
- **Decision**: Compile `simd_scalar.c`, `simd_sse42.c`, `simd_avx2.c`, and `simd_avx512.c` as separate translation units with explicit per-file ISA flags. Probe CPUID + `XGETBV` (`OSXSAVE`, XMM/YMM/ZMM OS state) once at init and populate a function dispatch table (`gpui_simd_ops_t`).
- **Alternatives**: GCC `__attribute__((target_clones))` (not uniformly portable across compilers/toolchains).
- **Trade-offs**: One indirect function call per batch operation (amortized to <0.1 ns over batch sizes >= 64 elements); guaranteed zero `SIGILL` on portable builds.

## ADR-005: Piece Table Rope + Fenwick Tree Virtualization
- **Context**: Editing 1,000,000-line files or scrolling 1,000,000 variable-height list items with naive arrays produces `O(N)` stalls.
- **Decision**: Use a Piece Table (`original` immutable buffer + append-only `add` buffer + piece descriptors with cached newline counts) for text editing, and a Binary Indexed Tree (Fenwick Tree) for variable-height `VirtualList` prefix sums (`O(log N)` height update and `O(log N)` scroll-offset-to-index lookup via binary lifting).
- **Alternatives**: Gap buffer (bad for multi-cursor/undo), linear prefix array (`O(N)` rebuild on single item resize).
- **Trade-offs**: Small memory overhead (8 bytes/item for Fenwick tree); sub-microsecond scroll and edit operations at 1M scale.

## ADR-006: Tile-Based SIMD Software Renderer + Vulkan 1.3 Backend
- **Context**: GUI frameworks must achieve high GPU throughput when hardware is available AND run deterministically in headless CI/cloud VMs without a GPU ICD for golden-image testing.
- **Decision**: Both backends consume the identical `gpui_scene_t` batched command stream. `vk_renderer.c` dynamically loads `libvulkan.so.1` and manages persistent staging ring buffers and frame-in-flight sync. `sw_renderer.c` bins primitives into 64x64 cache-resident tiles, performs dirty-rectangle clipping, and rasterizes SDF rounded rects, borders, shadows, and glyphs using SIMD premultiplied alpha blending.
- **Alternatives**: Software-only (no GPU acceleration on desktop), Vulkan-only (cannot run visual tests in headless Linux containers without lavapipe/GPU).
- **Trade-offs**: Maintain two backends behind one minimal vtable (`gpui_renderer_vtable_t`); enables bit-exact golden PNG visual regression testing everywhere.
