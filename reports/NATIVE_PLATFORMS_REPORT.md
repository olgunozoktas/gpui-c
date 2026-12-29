# GPUI-C Native Platforms, ARM64, Mobile & Docker Verification Report

> **Repository:** `olgunozoktas/gpui-c` (`v0.2.0`, base revision `f83af1de6adf`, local working tree)
> **Host Environment:** Ubuntu 24.04 LTS (`Linux 6.18.65 x86_64`), 4× Intel Xeon (`AVX-512`), Docker `29.10.0` + Buildx `v0.39.0`, `/dev/kvm` unavailable
> **Build Toolchain Closure:** Zero Node.js / npm / Emscripten anywhere in native, cross, web, or Docker flows
> **GitHub Actions Workflows:** Disabled (`disabled_manually` remotely; `.github/workflows/` removed locally; reference template stored in `ci/templates/multi-platform.yml`)
> **Push / Publish / Signing:** Not executed (held pending explicit user authorization)

---

## 1. Per-Platform Verification Matrix

Every stage uses explicit status vocabulary:
- `passed` — executed and verified on this host (or inside Docker on this host)
- `passed (QEMU)` — executed functionally under labeled `qemu-aarch64-static` user-mode emulation (NOT hardware timing/profiling)
- `blocked` — cannot execute on this Linux x86_64 host (requires native Windows, macOS + Xcode, or licensed Android SDK/KVM)
- `skipped` — intentionally not run because target hardware/browser engine is absent

| Platform / Target | Arch | Configured | Compiled | Linked | Packaged | Launched | Interacted | Visually Verified | Hardware Profiled |
|---|---|---|---|---|---|---|---|---|---|
| **Linux Desktop (X11)** | `x86_64` | `passed` | `passed` | `passed` | `passed` (`install` + `pkg-config`) | `passed` (Xvfb) | `passed` (`gui_smoke_runner`) | `passed` (PPM SHA-256 `1c7e5433...`) | `skipped` (headless VM) |
| **Linux Desktop (Wayland)** | `x86_64` | `passed` | `passed` | `passed` | `passed` (`xdg-shell` scanner) | `passed` (headless Weston, no `DISPLAY`) | `passed` (`gui_smoke_runner`) | `passed` (bit-exact with X11 `1c7e5433...`) | `skipped` (headless VM) |
| **Linux ARM64 + NEON** | `aarch64` | `passed` | `passed` | `passed` | `passed` (`ELF aarch64`, NEON `fmla`) | `passed (QEMU)` | `passed (QEMU)` (14/14 binaries) | `passed (QEMU)` (`fb_hash=0xc12bdc62`) | `blocked` (needs physical ARM64 Linux) |
| **Windows Desktop (x64)** | `x86_64` | `passed` (MinGW-w64) | `passed` (99/99 targets) | `passed` (`PE32+` `.exe`) | `passed` (`animated_dashboard.exe`, `gui_smoke_runner.exe`) | `blocked` (needs native Windows x64) | `blocked` | `blocked` | `blocked` |
| **Windows Desktop (ARM64)** | `arm64` | `blocked` (needs Windows ARM64/LLVM SDK) | `blocked` | `blocked` | `blocked` | `blocked` (needs native Windows ARM64) | `blocked` | `blocked` | `blocked` |
| **macOS AppKit** | `arm64` + `x86_64` | `blocked` (needs macOS + Xcode) | `blocked` | `blocked` | `blocked` (`ports/macos/build_universal_app.sh` ready) | `blocked` | `blocked` | `blocked` | `blocked` |
| **Android (NDK / 16 KB)** | `arm64-v8a`, `x86_64` | `blocked` (needs licensed `ANDROID_SDK_ROOT`) | `blocked` | `blocked` | `blocked` (`ports/android/` + `-z,max-page-size=16384` ready) | `blocked` (needs `/dev/kvm` AVD or device) | `blocked` | `blocked` | `blocked` |
| **iOS & iPadOS (UIKit)** | `arm64` / `sim` | `blocked` (needs macOS + Xcode + `simctl`) | `blocked` | `blocked` | `blocked` (`ports/ios/build_xcframework.sh` ready) | `blocked` | `blocked` | `blocked` | `blocked` |
| **Docker Dev Kit (5 services)** | `linux/amd64` | `passed` | `passed` | `passed` | `passed` (pinned Ubuntu 24.04 digest) | `passed` (`native`, `desktop`, `arm64`, `web`, `preview`) | `passed` (`network_mode=none`, uid `10001`) | `passed` (X11 == Wayland PPM, HTTP 200 + `application/wasm`) | `skipped` |
| **Browser WASM (Chromium)** | `wasm32` (`Scalar` + `SIMD128`) | `passed` | `passed` | `passed` | `passed` (`dist/web{,-gsap}`, `_site/wasm`) | `passed` (live Chromium `/gpui-c/`) | `passed` (0 console/CSP errors, 3.13× SIMD128) | `passed` (Scalar == SIMD128 `0xc12bdc62`) | `skipped` (Firefox/Safari unavailable) |

---

## 2. Capabilities Implemented & Exercised

### Portable ISO C23 Core & Cross-Architecture Parity
- **`include/gpui/config.h`**: Added `GPUI_ISFINITE(x)` (resolves `-Werror=float-conversion` on MinGW-w64) and unified backend macros (`GPUI_HAS_WAYLAND`, `GPUI_HAS_WIN32`, `GPUI_HAS_MACOS`, `GPUI_HAS_ANDROID`, `GPUI_HAS_IOS`).
- **`src/core/memory.c`**: Native Windows `_aligned_malloc`/`_aligned_realloc`/`_aligned_free` and `VirtualAlloc`/`VirtualFree` alongside POSIX `posix_memalign`/`mmap`.
- **`src/platform/scheduler.c`**: Native Windows `QueryPerformanceCounter`, `SRWLOCK`, `CONDITION_VARIABLE`, and `CreateThread`, plus Apple `__APPLE__` `pthread_cond_timedwait_relative_np` for macOS/iOS monotonic waits.
- **`src/simd/simd_neon.c`**: Full ARM64 NEON implementations of all 6 `gpui_simd_ops_t` operations (`vec4_add`, `mat4_mul`, `rect_intersect_batch`, `blend_src_over_batch`, `premultiply_rgba_batch`, `utf8_validate`), verified via `aarch64-linux-gnu-objdump` (`fmla`, `fcmge`) and differential testing against scalar reference.
- **Real Defect Caught & Fixed Across Architectures**: Mixed ASCII + non-ASCII UTF-8 strings (e.g., Turkish `"Merhaba dünya ğüşiöç"`) triggered an infinite loop in both `src/simd/simd_neon.c` and `src/simd/simd_wasm.c` when `gpui_scalar_validate_utf8_non_ascii_run` stopped on leading ASCII bytes inside a 16-byte SIMD chunk. Fixed in both backends and covered by `test_platform_acceptance` (Turkish, Arabic RTL, CJK, Emoji).
- **3-Architecture Bit-Exact Framebuffer Parity**: Shared `animated_dashboard` scene produced identical `fb_hash=0xc12bdc62` across **Linux ARM64 NEON (QEMU)**, **WASM SIMD128**, and **WASM Scalar**, and bit-exact 800×500 PPM screenshots across **X11 (Xvfb)** and **Native Wayland (headless Weston)** (`sha256=1c7e543362401a697b10bf03ec1b673bcb65328dc67ed9ab7fe412ce24b3559d`, `fb_hash=0xb3aaffa7`, `non_bg_pixels=363584`, `live_bytes=0`).

### Native Platform Backends (Shared `gpui_platform_vtable_t`)
- **Linux Native Wayland (`src/platform/platform_wayland.c`)**: Real `wayland-client` + CMake `wayland-scanner` `xdg-shell` codegen, double-buffered `wl_shm`, `wl_seat`, `wl_surface` frame callbacks, `wl_output` scale. Verified under headless `weston` with `env -u DISPLAY` (zero XWayland).
- **Windows Win32 (`src/platform/platform_win32.c`)**: Real `CreateWindowExW`, `WM_DPICHANGED`, top-down BGRA `StretchDIBits`, UTF-16→UTF-8 `WM_CHAR`, `MsgWaitForMultipleObjects`. Cross-compiled & linked warning-free via `win64-mingw` / `win64-mingw-gsap` presets (`99/99` PE32+ targets).
- **macOS AppKit (`src/platform/platform_macos.m`, `ports/macos/build_universal_app.sh`)**: Minimal AppKit `NSWindow`/`NSView`/`CGImage` bridge + Universal 2 `.app` packaging script.
- **Android NDK (`src/platform/platform_android.c`, `ports/android/`)**: `ANativeWindow` `RGBA_8888` + Choreographer + pinned Gradle shell + 16 KB ELF page alignment (`-Wl,-z,max-page-size=16384`).
- **iOS & iPadOS UIKit (`src/platform/platform_ios.m`, `ports/ios/`)**: `UIWindow`/`CADisplayLink` bridge + separate `iphoneos` (`arm64`) and `iphonesimulator` (`arm64;x86_64`) `xcodebuild -create-xcframework` script (never `lipo` across device and simulator).
- **Lifecycle Events & Formal Verification**: Added `GPUI_EVENT_POINTER_CANCEL`, `APP_SUSPEND`, `APP_RESUME`, `SURFACE_LOST`, `SURFACE_RECREATED`, `MEMORY_WARNING` in `include/gpui/event.h` and `src/app/app.c` with zero-jump monotonic clock rebasing on `APP_RESUME` (`suspend_resume_jump=0.0` verified in `test_platform_acceptance`) and formal verification in `specs/tla/NativePlatformLifecycle.tla` (`124` states generated, `32` distinct states, **0 errors**; **8/8 TLA+/TLC specs passing**).

### Docker Development Kit & Security Posture
- **`Dockerfile` & `compose.yaml` & `scripts/docker_desktop_test.sh`**:
  - Base image pinned by SHA-256 digest (`ubuntu:24.04@sha256:541f4bc68ba6724c7bbf055e3f8e9fd1be134f690a5521a22e7904249ed82f09`).
  - Non-root user `gpui` (`uid 10001`), `no-new-privileges:true`, zero `--privileged`, zero Docker socket mounts, `network_mode: "none"` on all build/test containers, read-only filesystem on `preview` bound to `127.0.0.1:8787`.
  - **All 5 runnable Docker services verified**:
    1. `native-test`: **PASSED** (13/13 CTest `GSAP=OFF/ON`, `animated_dashboard`, `verify_downstream_install.sh`)
    2. `desktop-test`: **PASSED** (Xvfb X11 + headless Weston native Wayland bit-for-bit identical PPM `1c7e5433...`)
    3. `arm64-test`: **PASSED** (`ELF aarch64`, NEON `fmla`, labeled QEMU `test_simd`, `test_platform_acceptance`, `test_gsap_adapter`, `animated_dashboard` `fb_hash=0xc12bdc62`)
    4. `web-test`: **PASSED** (8/8 offline supply-chain tests, all 4 WASM configs, 28 HTML pages, `_site/wasm/SHA256SUMS` 6/6 OK)
    5. `preview`: **PASSED** (`HTTP/1.0 200 OK` on `/gpui-c/`, `/gpui-c/api/`, and `Content-Type: application/wasm` on both `gpui-c-simd128.wasm` and `gpui-c-scalar.wasm`)

---

## 3. Verification Artifacts to Open

| Artifact | Purpose |
|---|---|
| `reports/RELEASE_REPORT.md` | Milestone 1 executive release report (WebAssembly, optional GSAP-C, GitHub Pages, AnTT Polyglot v2.0.0, CBMC, TLA+, Reviewers 1–5) |
| `reports/PLATFORM_CAPABILITY_REPORT.md` | Pre-flight host toolchain & honest execution route inventory |
| `artifacts/f83af1de6adf/linux/x86_64/20261229T001024Z/result.json` | Redacted Linux native verification bundle (`status=passed`, X11+Wayland PPMs, SHA256SUMS, `.tar.gz` archive) |
| `artifacts/f83af1de6adf/macos/x86_64/20261229T001128Z/result.json` | Honest blocked report (`exit 2`, `status=blocked`) on non-macOS host |
| `artifacts/f83af1de6adf/android-emulator/x86_64/20261229T001130Z/result.json` | Honest blocked report (`exit 2`, `status=blocked`) without licensed Android SDK |
| `reports/tla/NativePlatformLifecycle.log` | TLC proof log (`124` states, `32` distinct, 0 errors) |
| `LOCAL_TESTING.md` | Copy-pasteable local testing runbook for Linux, Docker, Windows x64/ARM64, macOS, Android, iOS/iPadOS |
| `ci/templates/multi-platform.yml` | Reference multi-platform CI template (kept outside `.github/workflows/` per user directive) |

---

## 4. Exact Reproducing Commands

```bash
# Host capability check (read-only)
./tools/doctor.sh

# Native Linux x64 + X11 (Xvfb) + Native Wayland (Weston) + ARM64 NEON (labeled QEMU)
./tools/verify.sh linux
./tools/bundle_report.sh "$(ls -td artifacts/*/linux/*/* | head -n 1)"

# Windows x64 PE32+ cross-compile (MinGW-w64)
cmake --preset win64-mingw && cmake --build --preset win64-mingw --parallel
cmake --preset win64-mingw-gsap && cmake --build --preset win64-mingw-gsap --parallel

# Multi-stage Docker Dev Kit (offline, non-root, zero Node.js)
docker compose config
docker compose build native-test desktop-test arm64-test web-test preview
docker compose run --rm native-test
docker compose run --rm desktop-test
docker compose run --rm arm64-test
docker compose run --rm web-test
docker compose up preview   # http://127.0.0.1:8787/gpui-c/

# Formal verification (8/8 TLA+/TLC specs + AnTT Polyglot v2.0.0 + CBMC)
./specs/tla/run_tlc.sh
./scripts/run_antt_if_available.sh
```

---

## 5. Remaining Local-Hardware Checks (Run on Physical Target Hosts)

1. **Windows x64 & Windows ARM64**: Run `pwsh -File ./tools/doctor.ps1` and `pwsh -File ./tools/verify.ps1 -Target windows -Arch x64` (and `-Arch arm64` on native Windows ARM64) to verify live Win32 windowing, Per-Monitor DPI v2, IME, and UI Automation.
2. **macOS (Apple Silicon & Intel)**: Run `./tools/verify.sh macos` on macOS + Xcode to compile Universal 2 `.app`, launch AppKit window, and verify Retina/VoiceOver.
3. **iOS & iPadOS**: Run `./tools/verify.sh ios-simulator` and `./tools/verify.sh ipad-simulator` on macOS + Xcode to build `GpuiC.xcframework` and verify `simctl` simulator runs.
4. **Android (ARM64 + 16 KB page size)**: Provision licensed `ANDROID_SDK_ROOT` locally, run `ANDROID_SDK_HOST_DIR="$ANDROID_SDK_ROOT" docker compose --profile android run --rm android-build` or `./tools/verify.sh android-emulator` on a KVM/HVF host.
5. **Physical ARM64 Linux & Cross-Browser (Firefox / Safari / Mobile)**: Hardware SIMD/NEON profiling on a physical ARM64 machine, and interactive WASM testing in Firefox and Safari/WebKit.
