# GPUI-C WebAssembly + GSAP-C Extension Baseline

Recorded before implementing the Node-free CMake WASM pipeline, GSAP-C C23 adapter, AnTT Polyglot integration, and catalog-driven GitHub Pages documentation site.

## Pinned Revisions
- **GPUI-C (`olgunozoktas/gpui-c`)**: `f83af1de6adff0a384241f3c59b68198b47fc444` (local uncommitted change: `.github/workflows/{ci.yml,pages.yml}` removed per explicit user directive; both GitHub workflows `472198586` and `472214071` set to `disabled_manually`).
- **GSAP-C (`olgunozoktas/gsap-c`, MIT)**: `f234a8d2daaf633b45c752640926923e0777d1fb`
  - Deterministic archive: `deps/cache/gsap-c-f234a8d2daaf633b45c752640926923e0777d1fb.tar.gz`
  - SHA-256: `a8f60d548448a58142807f49699b5aa694fd9dc9f6ff0de8034fe545d31f810e`
- **AnTT Polyglot (`olgunozoktas/antt-polyglot`, Apache-2.0)**: `200ff8c1838629ce06019e3c53d438ccb528b489` (optional formal verification tool, completely outside product runtime and build closure).
- **Open Design RS (`olgunozoktas/open-design-rs`)**: `01f75a74f6343df78186c524d11f0b3e1b364016` (design system & visual craft reference).

## Host Toolchain Inventory (Node-Free Build Closure)
| Tool | Version | Role |
|---|---|---|
| GCC | `13.3.0` (`Ubuntu 13.3.0-6ubuntu2~24.04.1`) | Native C23 compiler |
| Clang | `18.1.3` (`Ubuntu clang 18.1.3`) | Native Clang + `wasm32-unknown-unknown` cross-compiler |
| LLD (`wasm-ld`) | `18.1.3` (`Ubuntu LLD 18.1.3`) | WebAssembly linker (`-nostdlib`, `--no-entry`) |
| CMake | `3.28.3` | Build configuration & cross-compilation presets |
| Ninja | `1.11.1` | Build executor |
| Python 3 | `3.12.16` (stdlib only) | Catalog docs generator, WASM binary inspector, offline verifier, local preview server |
| CBMC | `5.95.1` | Bounded C model checker (optional formal verification) |
| OpenJDK / TLC | `21.0.13` / `tla2tools.jar v1.8.0` | TLA+ model checking (optional formal verification) |
| Cargo / rustc | `1.100.0` | Building optional `antt` binary & GPUI Rust comparison only |

Node.js, npm, npx, Emscripten, Yarn, pnpm, Bun, Deno, and JS bundlers are **excluded** from every build, test, docs, and packaging step.

## Native Baseline Verification (`build/release`)
- `ctest --test-dir build/release --output-on-failure`: **11/11 passed** (`0.76 sec`).
- Existing examples: `dashboard_app`, `code_editor_demo`, `stress_100k`.
- Existing benchmarks: `bench_allocators`, `bench_simd`, `bench_layout`, `bench_text`, `bench_renderer`, `bench_virtual_list`.
