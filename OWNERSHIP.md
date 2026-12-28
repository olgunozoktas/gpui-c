# GPUI-C Resource Ownership & Lifecycle Protocols

Every allocation and OS handle in GPUI-C has a single, statically documented owner and a deterministic destruction path.

## 1. Ownership Hierarchy

```text
gpui_app_t
 ├── gpui_entity_store_t   (owns entity payloads; invokes gpui_entity_dtor_fn on destroy)
 ├── gpui_reactive_graph_t (owns DAG nodes/edges; monotonic epoch shared by windows)
 ├── gpui_scheduler_t      (owns worker threads & bounded MPSC/SPSC task queues)
 └── gpui_interner_t       (owns interned UTF-8 strings)

gpui_window_t (borrows non-owning pointer to gpui_app_t; must be destroyed BEFORE gpui_app_destroy)
 ├── gpui_platform_window_t (owned via platform vtable create/destroy)
 ├── gpui_frame_arena_t     (owns 2x virtual-memory-backed arenas; flipped per frame)
 ├── gpui_layout_engine_t   (owns SoA layout buffers)
 ├── gpui_text_engine_t     (owns FT_Library, FT_Face, hb_font_t, A8 glyph atlas, shape cache)
 ├── gpui_renderer_t        (owns 64B-aligned RGBA8 framebuffer & CSR tile-binning buffers)
 ├── gpui_event_queue_t     (owns coalescing ring buffer)
 └── gpui_keymap_t          (owns keybinding table)
```

## 2. Generational Handle Protocol (`gpui_handle_t`)
- 64-bit value: `[8-bit tag | 24-bit generation | 32-bit slot index]`.
- `generation == 0` is reserved for `GPUI_HANDLE_NULL`.
- Destroying an entity increments the slot's generation before returning the slot to the free list; stale handles fail validation deterministically (`GPUI_ERR_STALE_HANDLE`).
- Slots whose generation reaches `GPUI_HANDLE_MAX_GEN` (`0xFFFFFF`) are **permanently retired** (never reused), eliminating wrap-around ABA bugs (formally verified in `specs/tla/GenerationalHandle.tla` and `tests/test_handle_tla_conformance.c`).

## 3. Window & App Teardown Ordering
- Callers must destroy all `gpui_window_t` instances before calling `gpui_app_destroy(app)`.
- Internally, `gpui_window_destroy` releases all owned subsystems and never dereferences a freed `gpui_app_t`.
- `gpui_app_destroy` requests scheduler shutdown, drains/joins all worker threads cleanly, then tears down the interner, reactive graph, and entity store (running every remaining entity's destructor deterministically).

## 4. Allocator Contract
- Custom `gpui_allocator_t` implementations must provide non-null `alloc` and `free` (and `realloc` where resizeable structures like `gpui_piece_table_t` or `gpui_renderer_t` are used).
- Every `free(ctx, ptr, size)` call receives the exact byte size previously passed to `alloc` or `realloc` so sized-deallocation trackers (`gpui_debug_allocator_t`) maintain exact live-byte accounting.
