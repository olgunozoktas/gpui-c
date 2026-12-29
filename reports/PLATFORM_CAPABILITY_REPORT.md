# GPUI-C Native Platforms, ARM64 & Docker Capability Report

Recorded on the Linux x86_64 DevBox before choosing per-target build and execution routes.

## Host Environment
- **Host OS**: Ubuntu 24.04 LTS (`Linux 6.18.65 x86_64`)
- **Host CPU**: 4× `Intel(R) Xeon(R) CPU @ 2.00GHz` (`sse4.2`, `avx2`, `fma`, `avx512f/dq/bw/vl`)
- **Actual Process Architecture**: `x86_64` (LP64)
- **Virtualization (`/dev/kvm`)**: **Unavailable** (`No such file or directory` — nested KVM disabled in sandbox)
- **Docker Engine**: Docker `29.10.0` + Docker Buildx `v0.39.0` (**Available & running**)

## Installed Native, Cross, and Headless Toolchains
| Tool / Library | Version / Path | Target Role |
|---|---|---|
| `gcc` / `clang-18` | `13.3.0` / `18.1.3` | Native Linux x86_64 C23 builds & sanitizers |
| `aarch64-linux-gnu-gcc` | `13.3.0` (`libc6-dev-arm64-cross`) | Native Linux AArch64 cross-compilation + ARM64 NEON |
| `qemu-aarch64-static` | `8.2.2` | Explicitly labeled QEMU user-mode execution of AArch64 binaries |
| `x86_64-w64-mingw32-gcc` | `13-win32` (`mingw-w64 11.0.1`) | Windows x86_64 PE32+ cross-compilation & Win32 header verification |
| `Xvfb` + `libx11` | `x11 1.8.7` | Isolated X11 GUI testing |
| `weston` + `wayland-client` + `wayland-scanner` | `weston 13.0.0`, `wayland 1.22.0`, `wayland-protocols 1.45` | Isolated headless native Wayland GUI testing (no XWayland) |
| `clang-18` + `wasm-ld-18` | `18.1.3` | Node-free WebAssembly Scalar + SIMD128 regression |
| `docker` + `buildx` | `29.10.0` / `v0.39.0` | Multi-stage Docker development kit execution |
| `java` / `gradle` | OpenJDK `21` / Gradle installed | Android host shell inspection (Android SDK/NDK not pre-provisioned) |
| Xcode / macOS SDK / iOS Simulator | **Unavailable** (Linux host) | Requires Apple hardware running macOS + Xcode |
| Windows host / Windows ARM64 host / `pwsh` | **Unavailable** (Linux host) | Requires native Windows x64 and Windows ARM64 hosts |

## Honest Per-Target Execution Route
| Target | Architectures | Achievable on This Host | Requires Local / Native Hardware |
|---|---|---|---|
| **Linux x86_64** | `x86_64` | Full configure, compile, link, install consumer, CTest, ASan+UBSan, Xvfb X11, headless Weston Wayland, Docker `native-test` + `desktop-test` | Physical Wayland/X11 monitor & GPU Vulkan profiling |
| **Linux AArch64** | `aarch64` | Full cross-compile (`GSAP=OFF/ON`), NEON instruction verification via `objdump`, CTest + `animated_dashboard` under labeled `qemu-aarch64-static`, Docker `arm64-test` | Physical ARM64 SBC / server hardware profiling |
| **Windows Desktop** | `x86_64`, `arm64` | Full `x86_64` PE32+ cross-compile & link (`mingw-w64`) of `libgpui_c` + Win32 backend + `animated_dashboard.exe` (`GSAP=OFF/ON`); PowerShell verification scripts (`tools/doctor.ps1`, `tools/verify.ps1`) | Native Windows x64 & native Windows ARM64 launch, DPI/IME/UI Automation & screenshot verification |
| **macOS** | `arm64`, `x86_64` | Complete Objective-C AppKit backend (`src/platform/platform_macos.m`), CMake `.app` + Universal 2 packaging, `./tools/verify.sh macos` | macOS + Xcode compile, launch, Retina/VoiceOver/XCTest verification |
| **Android** | `arm64-v8a`, `x86_64` | Complete NDK `ANativeWindow`/`AChoreographer` backend (`src/platform/platform_android.c`), pinned Gradle + 16 KB page-size shell (`ports/android/`), Docker `android-build` recipe, `./tools/verify.sh android-emulator` | Licensed Android SDK/NDK build + KVM-accelerated AVD or physical device execution |
| **iOS & iPadOS** | `arm64` (device + sim), `x86_64` (sim) | Complete UIKit/CADisplayLink backend (`src/platform/platform_ios.m`), separate device/simulator XCFramework script (`ports/ios/`), `./tools/verify.sh ios-simulator` & `ipad-simulator` | macOS + Xcode + `simctl` iPhone/iPad simulator & physical device verification |
| **Browser WASM** | `wasm32` (Scalar + SIMD128) | Full Node-free rebuild, SHA-256 verification, Chromium live test, Docker `web-test` + `preview` | Firefox / Safari / mobile browser testing |
