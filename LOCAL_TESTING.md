# GPUI-C Local Multi-Platform & Docker Verification Guide

One ISO C23 codebase (`GPUI-C` + `GPUI-Kit` + optional pinned `GSAP-C`), **zero Node.js**, offline-verifiable dependencies, and one-command local verification with redacted portable reports under `artifacts/<revision>/<target>/<arch>/<run-id>/`.

> **Important Scope Boundary:**
> - **Docker** provides repeatable **Linux x86_64**, **Linux ARM64** (native ARM64 or labeled QEMU user-mode), **X11 (Xvfb)**, **native Wayland (headless Weston)**, **WebAssembly (Scalar + SIMD128)**, and **Android NDK** builds.
> - **Docker on Linux cannot replace native Windows Win32 execution, Xcode, macOS AppKit, or the iOS/iPadOS Simulator.** Run the native host quickstarts below on Windows and macOS for those targets.
> - **GitHub Actions workflows** are intentionally disabled per repository owner directive; reference multi-platform CI templates live in `ci/templates/multi-platform.yml`.

---

## 1. Host / Target Capability Matrix

| Host OS | Supported Build Targets | Supported Execution Targets | Disk / RAM |
|---|---|---|---|
| **Linux x86_64** | Linux x64, Linux ARM64 (cross), Windows x64 PE32+ (MinGW cross), WebAssembly (Scalar + SIMD128), Android NDK (with local SDK) | Linux x64 (headless, Xvfb X11, headless Weston Wayland), Linux ARM64 (labeled QEMU functional only), Docker dev kit, WebAssembly (local browser), Android AVD (only with `/dev/kvm`) | 8 GB disk / 8 GB RAM |
| **Linux ARM64** | Linux ARM64 native, WebAssembly | Linux ARM64 native + NEON hardware profiling, X11, Wayland, Docker ARM64 | 8 GB disk / 8 GB RAM |
| **Windows x64** | Windows x64, Windows ARM64 (cross-compile allowed) | Windows x64 native Win32 (`ARM64` execution marked `blocked`/pending until run on native Windows ARM64) | 10 GB disk / 8 GB RAM |
| **Windows ARM64** | Windows ARM64 native, Windows x64 | Windows ARM64 native Win32 (distinguished from ARM64EC/x64 emulation) | 10 GB disk / 8 GB RAM |
| **Apple Silicon macOS** | macOS `arm64` + `x86_64` (Universal 2), iOS/iPadOS `iphoneos` (`arm64`) + `iphonesimulator` (`arm64;x86_64`) | macOS native `arm64` AppKit, iPhone & iPad Simulators (`xcrun simctl`), Android AVD (HVF) | 25 GB disk (Xcode) / 16 GB RAM |
| **Intel macOS** | macOS `x86_64` + `arm64`, iOS/iPadOS slices | macOS native `x86_64` AppKit, x86_64 iOS/iPadOS Simulator | 25 GB disk (Xcode) / 16 GB RAM |

---

## 2. Quickstart: Linux Native (Without Docker)

### Prerequisites
- CMake `>= 3.25`, Ninja `>= 1.11`, GCC `>= 13` or Clang `>= 18`, Python `3.10+` (stdlib only)
- Optional GUI/cross packages: `libx11-dev`, `libwayland-dev`, `wayland-protocols`, `xvfb`, `weston`, `gcc-aarch64-linux-gnu`, `qemu-user-static`, `mingw-w64`

### Commands
```bash
# 1. Inspect host build vs. execution capabilities (read-only, zero silent installs)
./tools/doctor.sh

# 2. Run full Linux native verification (GSAP=OFF/ON, downstream install, X11 Xvfb, Wayland Weston, ARM64 QEMU)
./tools/verify.sh linux

# 3. Validate & bundle the redacted portable report (local .tar.gz only; never uploads)
./tools/bundle_report.sh "$(ls -td artifacts/*/linux/*/* | head -n 1)"
```

---

## 3. Quickstart: Docker Development Kit (Linux / Docker Desktop)

### Prerequisites
- Docker Engine `>= 24` with Docker Compose v2 and Buildx (`docker compose version`, `docker buildx version`).
- Zero privileged containers, zero Docker socket mounts, non-root execution (`uid 10001`).

### Tested Command Contract
```bash
docker compose config
docker compose build native-test desktop-test arm64-test web-test preview
docker compose run --rm native-test
docker compose run --rm desktop-test
docker compose run --rm arm64-test
docker compose run --rm web-test
docker compose up preview            # Serves http://127.0.0.1:8787/gpui-c/
```

Or run the entire Docker verification suite with one command:
```bash
./tools/verify.sh docker
```

### Android NDK Container Build (Requires Locally Provisioned, Licensed SDK)
Android SDK licenses and signing keys are **never** baked into Docker images. Mount your local licensed SDK read-only:
```bash
ANDROID_SDK_HOST_DIR="$HOME/Android/Sdk" docker compose --profile android run --rm android-build
```

### Project-Scoped Cleanup (Preserves Unrelated Docker Data)
```bash
docker compose down --remove-orphans
```

---

## 4. Quickstart: Windows (x64 & ARM64 Native)

### Prerequisites
- Windows 10/11 (x64 or native ARM64)
- PowerShell 7 (`pwsh`), CMake `>= 3.25`, Ninja, Clang `>= 18` (LLVM or Visual Studio Build Tools with Windows SDK)

### Commands
```powershell
pwsh -File ./tools/doctor.ps1
pwsh -File ./tools/verify.ps1 -Target windows -Arch x64
pwsh -File ./tools/verify.ps1 -Target windows -Arch arm64
pwsh -File ./tools/verify.ps1 -Target android-emulator
```
- On Windows x64, `-Arch arm64` compiles the ARM64 PE binary and exits `2` (`blocked`) for execution so ARM64 execution is never falsely marked verified on an x64 host.

---

## 5. Quickstart: macOS (Apple Silicon & Intel) + iOS / iPadOS Simulators

### Prerequisites
- macOS with the full Xcode application and an installed iOS Simulator runtime, CMake `>= 3.25`, Ninja, Python 3.
- Keep local code-signing identities out of version control; the library is unsigned and the account Simulator bundle uses an ad hoc signature.

### Commands
```bash
./tools/doctor.sh
./tools/verify.sh macos
./tools/verify.sh ios-simulator
./tools/verify.sh ipad-simulator
```
The two simulator verification targets build the library and list installed
devices. To actually launch the [offline account form](ports/ios/README.md),
boot a disposable simulator in Xcode and run the following for each device.
Replace `booted` with the device UDID if more than one is running.

```sh
GPUI_ENABLE_GSAP=OFF bash ports/ios/build_xcframework.sh
bash ports/ios/run_account.sh booted smoke
```

- `ports/ios/build_xcframework.sh` builds `iphoneos` (`arm64`) and `iphonesimulator` (`arm64;x86_64`) **separately** and packages `dist/ios/GpuiC.xcframework` via `xcodebuild -create-xcframework` (never `lipo` across device and simulator).

---

## 6. Android Emulator & Physical Device Notes

- Requires a locally provisioned, licensed `ANDROID_SDK_ROOT` containing `ndk/27.2.12479018`, `platforms/android-35`, `build-tools/35.0.0`, `platform-tools` (`adb`), and `emulator`.
- Native libraries are linked with `-Wl,-z,max-page-size=16384` for 16 KB page-size Android 15+ devices.
- Physical device installation is strictly opt-in using an explicit serial (`adb -s <SERIAL> install -r ...`) and never resets or modifies existing user data.
- Emulator runs validate functional behavior only; never infer real ARM GPU frame rates or thermal behavior from emulation.

---

## 7. Exit Codes & Troubleshooting

| Exit Code | Meaning |
|---|---|
| `0` | All required checks for the target passed |
| `1` | One or more executed checks failed (inspect `artifacts/<rev>/<target>/<arch>/<run-id>/run.log`) |
| `2` | Incomplete / blocked — required host OS, SDK, or virtualization is unavailable on this machine |

### Common Issues
- **Wayland test fails with missing socket**: Ensure `XDG_RUNTIME_DIR` exists with `chmod 700` and `weston --backend=headless` is installed (`sudo apt-get install weston wayland-protocols`).
- **Offline GSAP-C verification fails**: Run `GPUI_OFFLINE=1 ./scripts/prepare_deps.sh && ./scripts/verify_deps.sh` from repo root.
- **Port 8787 already in use during `docker compose up preview`**: Stop any existing local `serve_static.py` process before starting `preview`.
