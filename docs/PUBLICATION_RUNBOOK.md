# GPUI-C WebAssembly & GitHub Pages — Security, ABI & Publication Runbook

## 1. Trust Boundary & Supply-Chain Threat Model
- **Acquisition vs. Compilation**: `deps/manifest.json` pins every external input by full 40-char Git commit hash, exact archive path, license, and SHA-256 digest. `scripts/prepare_deps.sh` validates SHA-256 and safe tar paths *before* extracting into `deps/src/`. `CMakeLists.txt` runs `scripts/verify_deps.sh` before compiling `gpui_gsap_private`.
- **Mitigated Threats**:
  - Mutable upstream branches/tags -> rejected by 40-char commit hash check.
  - Altered/corrupted archive -> rejected by SHA-256 before extraction (proven by `scripts/test_supply_chain_failures.sh` Test 3).
  - Unverified/stale local cache -> rejected by `.gpui_verified_stamp.json` validation (Test 6).
  - Mixed-revision or GSAP-mismatched WASM packaging -> rejected by `.wasm.meta.json` check in `scripts/package_web.py`.
  - Node.js / npm / JS bundler supply-chain surface -> completely eliminated (`node_required: false`).
  - Remote CDN / Google Fonts / third-party telemetry -> forbidden and rejected by `scripts/verify_docs_site.py`.
- **Residual Trust**:
  - Repository maintainers reviewing `deps/manifest.json` updates.
  - Host OS package provenance (`clang-18`, `wasm-ld-18`, `gcc-13`, `cmake`, `ninja`, `python3`).
  - Target browser origin serving static HTML and `wasm/manifest.json` together (note: an attacker controlling both HTML and `manifest.json` on the origin can replace both; use `scripts/package_web.py verify` independently for offline package verification).

## 2. WebAssembly ABI v2 & Memory Model
- **Freestanding Target**: `clang-18 --target=wasm32-unknown-unknown -nostdlib` + `wasm-ld` (`--no-entry`, `--gc-sections`, `--export-dynamic`, `--initial-memory=16777216`, `--max-memory=268435456`).
- **Exact Imports**: Single host import `env.now_ms() -> f64` (`performance.now()`). Zero WASI imports, zero Emscripten glue, zero SharedArrayBuffer/COOP/COEP requirement.
- **Multi-Instance Isolation**: `gpui_web_create(w, h, dpr)` returns a generation-tagged 32-bit handle (`(gen << 16) | (slot + 1)`), supporting up to 8 concurrent canvases with zero shared mutable singleton.
- **Linear-Memory View Safety**: `gpui_web_fb_ptr(handle)` returns a borrowed RGBA8 offset valid until the next `gpui_web_step` / `gpui_web_resize` / `gpui_web_destroy`. `wasm/gpui-c.js` recreates `Uint8ClampedArray` and `ImageData` on every present after checking `ptr + w * h * 4 <= memory.buffer.byteLength`, preventing detached-ArrayBuffer faults after `memory.grow`.
- **Idle-Frame Sleep**: `gpui_web_step(handle, now_ms)` returns bit 0 (`rendered`) | bit 1 (`needs_next_frame`). When `needs_next_frame == 0`, the browser host stops `requestAnimationFrame` immediately (zero permanent rAF polling on static UI).

### Passive pointer motion

The button, checkbox and switch WASM scenes (100–102) compare membership
in the last painted enabled bounds. Motion without a button transition
within the same region updates coordinates but can leave the frame clean.
The JavaScript host must still request a step and honor both result bits.
Do not use synthetic moves as a force-redraw API. To force redraw of these
examples, call gpui_web_select_scene with the current scene ID before
stepping. Resizes, property updates, queued clicks, drag controls and
animation work keep their normal paths. A clean step retains the current
canvas and accessibility nodes. Native event delivery is unchanged.

## 3. Strict Delivery Headers (Self-Hosting vs. GitHub Pages)
### Self-Hosting (Nginx / Caddy / Apache)
```http
Content-Security-Policy: default-src 'self'; script-src 'self' 'wasm-unsafe-eval'; style-src 'self'; img-src 'self' data:; connect-src 'self'; font-src 'self'; object-src 'none'; base-uri 'self'; frame-ancestors 'none'
X-Content-Type-Options: nosniff
Referrer-Policy: no-referrer
Content-Type: application/wasm   # for *.wasm
```
### GitHub Pages
GitHub Pages serves `.wasm` with `application/wasm` automatically and does not permit arbitrary custom HTTP headers. Every generated HTML page embeds an early `<meta http-equiv="Content-Security-Policy" ...>` enforcing all meta-supported directives, includes `.nojekyll`, `404.html`, and `sitemap.xml`, and requires zero cross-origin isolation (`COOP`/`COEP`) headers.

## 4. Node-Free Build, Verify & Publication Procedure
```sh
# 1. Offline dependency check & all 6 native/WASM configurations
GPUI_OFFLINE=1 ./scripts/prepare_deps.sh
./scripts/verify_deps.sh
./scripts/build_all_6_configs.sh

# 2. Generate & verify GitHub Pages artifact in _site/ under /gpui-c/
cmake --build --preset web-scalar-gsap --target pages_package

# 3. Preview locally under the exact GitHub Pages prefix
cmake --build --preset web-scalar-gsap --target docs_serve
# Open http://127.0.0.1:8787/gpui-c/  (Ctrl+C to stop)
```

### Authorized Publishing to `gh-pages` Branch (No GitHub Actions Required)
Only execute after explicit maintainer authorization:
```sh
# Create an isolated worktree for gh-pages so main branch is never touched
git worktree add /tmp/gpui-pages gh-pages
rsync -a --delete --exclude '.git' _site/ /tmp/gpui-pages/
git -C /tmp/gpui-pages add -A
git -C /tmp/gpui-pages commit -m "Publish verified GPUI-C docs & WASM site"
git -C /tmp/gpui-pages push origin gh-pages
git worktree remove /tmp/gpui-pages
```

### Optional scene selection during ABI 2 creation

For a known numeric scene, `mountCanvas` uses
`gpui_web_create_scene(width, height, dpr, scene_id)` when available.
A zero handle indicates failure. Older modules use `gpui_web_create` and
`gpui_web_select_scene`. Omitting the scene ID preserves the default
immediately readable gallery. Numeric zero explicitly requests the gallery.

Raw callers must call `gpui_web_step(handle, now_ms)` before switching
scenes or consuming a deferred frame. Until the first paint, framebuffer
offset, width, height and hash return zero. The optional
`gpui_web_frame_count(handle)` returns the low 32 bits of successfully
submitted frames and zero for an invalid handle. Browser display timing
is outside this counter. Diagnostics scene 5 needs the previous gallery
statistics, so it retains the gallery paint and then draws diagnostics
on the first step. Switching to diagnostics from another deferred scene
before stepping has no previous gallery frame to inspect.

The time-zero update runs even for a deferred mount. It establishes the
animation baseline and runs the reactive flush. Omitting this step changed
both GSAP adapter previews during prototyping. Check both entry points
with `scripts/test_catalog_wasm.py` and the compatibility matrix described
in TESTING.md before replacing the loader and binaries together.
