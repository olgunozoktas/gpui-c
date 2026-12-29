# GPUI-C + GSAP-C Integration Guide (Native & WebAssembly)

## Architecture
- **Optional Compile-Time Switch**: `-DGPUI_ENABLE_GSAP=ON` (default `OFF`).
- When `GPUI_ENABLE_GSAP=OFF`: zero GSAP-C archives are required, zero GSAP-C headers/sources are compiled, and zero `gsap_*` symbols exist in `libgpui_c.a`, `libgpui_c.so`, or `gpui-c-*.wasm`.
- When `GPUI_ENABLE_GSAP=ON`: CMake verifies `deps/src/gsap-c` against `deps/manifest.json` via `scripts/verify_deps.sh`, compiles pinned GSAP-C (`f234a8d2daaf633b45c752640926923e0777d1fb`, MIT) as private object target `gpui_gsap_private`, and links it directly into `libgpui_c` and the **same** GPUI-C WASM module (zero second WASM instance, zero JS animation bridge).

## Public C23 Header (`include/gpui/gsap.h`)
Downstream consumers include ONLY `<gpui/gpui.h>` and `<gpui/gsap.h>` — zero private GSAP structs leak into the GPUI-C public ABI.

### Supported Pinned GSAP-C Surface
- **Engine storage**: `gsap_engine_required_bytes` + `gsap_engine_init` via host `gpui_allocator_t` (atomic cleanup on OOM).
- **Safe Bounded Recycling**: Upstream GSAP-C allocates targets monotonically without `gsap_target_destroy`. `src/app/gsap_adapter.c` wraps targets in generation-checked `gpui_gsap_binding_t { slot, generation }`, kills all active tweens via `gsap_kill_tweens_of(e, tid, 0xFFFF)` before recycling a slot, and bumps `generation` so recycled VirtualList rows or views NEVER receive stale tween writes.
- **Single Clock Owner**: `gpui_gsap_step(g, dt_sec, frame_token, &changed, &hint)` deduplicates identical `frame_token` calls across multi-window setups and integrates into `gpui_window_step_frame_timed`.
- **Deferred Callback Safety**: Structural mutations (`gpui_gsap_unbind`, `gpui_gsap_reset`) invoked inside `on_event` callbacks are queued and flushed at the documented safe point immediately after event iteration; nested tweens created during callbacks survive intact.
- **Reduced Motion**: `gpui_gsap_set_reduced_motion(g, true)` collapses duration & delay to `0.0` while preserving deterministic `GPUI_GSAP_EV_COMPLETE` callbacks.

## Downstream Standalone C Consumer Build (No Private Headers, No Node.js)
```sh
# Install GPUI-C + GSAP-C locally into /tmp/gpui-prefix
cmake --preset release-gsap
cmake --build --preset release-gsap --parallel
cmake --install build/release-gsap --prefix /tmp/gpui-prefix

# Compile a downstream app using ONLY public installed headers + pkg-config
# (Use -std=c2x on GCC 13, or -std=c23 on GCC 14+ / Clang 18)
PKG_CONFIG_PATH=/tmp/gpui-prefix/lib/pkgconfig \
gcc -std=c2x -O2 my_app.c $(PKG_CONFIG_PATH=/tmp/gpui-prefix/lib/pkgconfig pkg-config --cflags --libs gpui-c) -o my_app
LD_LIBRARY_PATH=/tmp/gpui-prefix/lib ./my_app
```
