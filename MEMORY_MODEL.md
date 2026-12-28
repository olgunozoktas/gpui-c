# GPUI-C Memory Model & Allocator Architecture

## 1. Zero Steady-State Allocation Principle
GPUI-C separates memory by **lifetime** rather than calling general-purpose `malloc`/`free` per widget or per frame:

| Lifetime Tier | Allocator | Allocation Cost | Reclamation | Backing Mechanism |
|---|---|---|---|---|
| **Per-Frame Transient** | `gpui_frame_arena_t` (double-buffered `gpui_arena_t`) | Bump pointer (`O(1)`, ~4.8 ns/obj) | `O(1)` flip + offset reset | POSIX `mmap(PROT_NONE)` reservation + `mprotect` lazy page commit (heap fallback on non-POSIX) |
| **Fixed-Size Objects** | `gpui_slab_t` | Intrusive free-list pop (`O(1)`, ~10.8 ns/alloc+free) | `O(1)` free-list push; power-of-two `stride_shift` eliminates 64-bit `divq` | Backing `gpui_allocator_t` |
| **Long-Lived Entities** | `gpui_slot_map_t` + `gpui_entity_store_t` | O(1) free-slot pop | Generational bump prevents ABA/UAF | Backing `gpui_allocator_t` |
| **Interned Identifiers** | `gpui_interner_t` | Arena-backed string storage + open-addressed hash table | Bulk teardown on destroy | Backing `gpui_allocator_t` |
| **Debug & Budget Audit** | `gpui_debug_allocator_t` | Atomic counters (`live_allocs`, `peak_bytes`, `frame_allocs`, `max_bytes` hard cap) | Leak check (`live_allocs == 0`) & OOM injection | Wraps any `gpui_allocator_t` |

## 2. Alignment, Overflow & Aliasing Rules
- **Absolute Address Alignment**: `gpui_arena_alloc` aligns the actual returned virtual address (`(uintptr_t)base + offset`) rather than assuming `base` is aligned beyond page size, supporting arbitrary power-of-two alignments (verified >64 B in regression tests).
- **Checked Arithmetic**: Every byte-count calculation (`count * sizeof(T)`, `offset + size`, capacity doubling) uses `gpui_ckd_mul_size` / `gpui_ckd_add_size` / `gpui_align_up_checked` (ISO C23 `<stdckdint.h>` with portable fallback, bounded-verified in CBMC).
- **OOM Unwind Integrity**: Multi-array initializers (`gpui_sparse_set_create`, `gpui_entity_store_create`, `gpui_layout_create`, `gpui_reactive_create`) track exact allocated capacities and unwind partial allocations cleanly on failure without leaking or passing mismatched sizes to `backing.free`.
- **Strict Aliasing**: Unaligned multi-byte reads (e.g. SWAR newline counting in `piece_table.c`, 8-byte word hashing in `intern.c`) use `memcpy(&word, ptr, sizeof(word))`, which compiles to a single unaligned load instruction with zero strict-aliasing UB.

## 3. Steady-State Verification
In `tests/test_widgets_e2e.c`, a full widget dashboard frame (Dock, Button, Checkbox, Switch, Slider, Progress, Tabs, Accordion, Badge, 100K-row DataTable chrome, Piece-Table CodeEditor, Toast, HarfBuzz/FreeType text, CSR tile renderer) runs wrapped in `gpui_debug_allocator_t`:
- **Steady-state heap allocations per frame**: `0` (`frame_allocs = 0`, `frame_bytes = 0`).
- **Live allocations after teardown**: `0` (`live_allocs = 0`), independently confirmed by AddressSanitizer/LeakSanitizer and Valgrind Memcheck (0 errors across all 11 test binaries).
