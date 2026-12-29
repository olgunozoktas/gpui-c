# syntax=docker/dockerfile:1.7
# GPUI-C Multi-Stage Node-Free Docker Development Kit
# - Zero Node.js / npm / Emscripten anywhere in the image
# - Non-root execution (uid 10001 gpui)
# - Supports linux/amd64 and linux/arm64 via Docker Buildx
# - Note: Docker validates Linux x86_64, Linux ARM64, X11, Wayland, WASM, and Android NDK builds;
#   Win32 execution requires native Windows, and macOS/iOS/iPadOS require macOS + Xcode.

ARG UBUNTU_IMAGE=ubuntu:24.04@sha256:541f4bc68ba6724c7bbf055e3f8e9fd1be134f690a5521a22e7904249ed82f09

FROM ${UBUNTU_IMAGE} AS base
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update -qq && apt-get install -y -qq --no-install-recommends \
    ca-certificates \
    cmake \
    ninja-build \
    gcc \
    clang-18 \
    lld-18 \
    python3 \
    pkg-config \
    file \
    git \
    libfreetype-dev \
    libharfbuzz-dev \
    libfribidi-dev \
    libfontconfig1-dev \
    libpng-dev \
    libx11-dev \
    libwayland-dev \
    wayland-protocols \
    libvulkan-dev \
    && rm -rf /var/lib/apt/lists/* \
    && useradd -m -u 10001 -s /bin/bash gpui \
    && mkdir -p /src && chown gpui:gpui /src

WORKDIR /src

# ---------------------------------------------------------------------------
# Stage 1: native-test (Linux CMake + CTest + headless renders + installed consumer)
# ---------------------------------------------------------------------------
FROM base AS native-test
COPY --chown=gpui:gpui . /src
USER gpui
CMD ["bash", "-lc", "\
    set -euo pipefail && \
    echo \"[native-test] arch=$(uname -m) cc=$(gcc --version | head -n1)\" && \
    GPUI_OFFLINE=1 ./scripts/prepare_deps.sh && ./scripts/verify_deps.sh && \
    cmake --preset release && cmake --build --preset release --parallel && \
    ctest --test-dir build/release --output-on-failure && \
    cmake --preset release-gsap && cmake --build --preset release-gsap --parallel && \
    ctest --test-dir build/release-gsap --output-on-failure && \
    ./build/release-gsap/animated_dashboard --trace-json > /tmp/docker_native_dash.json && \
    ./scripts/verify_downstream_install.sh && \
    echo '[native-test] PASS'"]

# ---------------------------------------------------------------------------
# Stage 2: desktop-test (Isolated Xvfb X11 + Headless Weston native Wayland)
# ---------------------------------------------------------------------------
FROM base AS desktop-test
RUN apt-get update -qq && apt-get install -y -qq --no-install-recommends \
    xvfb \
    weston \
    && rm -rf /var/lib/apt/lists/*
COPY --chown=gpui:gpui . /src
USER gpui
CMD ["bash", "/src/scripts/docker_desktop_test.sh"]

# ---------------------------------------------------------------------------
# Stage 3: arm64-test (Linux AArch64 + NEON build & labeled QEMU execution)
# ---------------------------------------------------------------------------
FROM base AS arm64-test
RUN apt-get update -qq && apt-get install -y -qq --no-install-recommends \
    gcc-aarch64-linux-gnu \
    libc6-dev-arm64-cross \
    binutils-aarch64-linux-gnu \
    qemu-user-static \
    && rm -rf /var/lib/apt/lists/*
COPY --chown=gpui:gpui . /src
USER gpui
CMD ["bash", "-lc", "\
    set -euo pipefail && \
    GPUI_OFFLINE=1 ./scripts/prepare_deps.sh && ./scripts/verify_deps.sh && \
    cmake --preset linux-arm64 && cmake --build --preset linux-arm64 --parallel && \
    cmake --preset linux-arm64-gsap && cmake --build --preset linux-arm64-gsap --parallel && \
    file build/linux-arm64-gsap/test_simd && \
    aarch64-linux-gnu-objdump -d build/linux-arm64-gsap/CMakeFiles/gpui_c_obj.dir/src/simd/simd_neon.c.o | grep -q 'fmla' && \
    echo '[arm64-test] Running under QEMU user-mode emulation (functional coverage only):' && \
    QEMU_LD_PREFIX=/usr/aarch64-linux-gnu qemu-aarch64-static build/linux-arm64-gsap/test_simd && \
    QEMU_LD_PREFIX=/usr/aarch64-linux-gnu qemu-aarch64-static build/linux-arm64-gsap/test_platform_acceptance && \
    QEMU_LD_PREFIX=/usr/aarch64-linux-gnu qemu-aarch64-static build/linux-arm64-gsap/test_gsap_adapter && \
    QEMU_LD_PREFIX=/usr/aarch64-linux-gnu qemu-aarch64-static build/linux-arm64-gsap/animated_dashboard --trace-json > /tmp/arm64_dash.json && \
    echo '[arm64-test] PASS (ELF aarch64 + NEON verified under labeled QEMU)'"]

# ---------------------------------------------------------------------------
# Stage 4: web-test (Node-free Scalar + SIMD128 WASM + Pages verification)
# ---------------------------------------------------------------------------
FROM base AS web-test
COPY --chown=gpui:gpui . /src
USER gpui
CMD ["bash", "-lc", "\
    set -euo pipefail && \
    GPUI_OFFLINE=1 ./scripts/prepare_deps.sh && ./scripts/verify_deps.sh && \
    ./scripts/test_supply_chain_failures.sh && \
    for p in web-scalar web-simd128 web-scalar-gsap web-simd128-gsap; do \
        cmake --preset \"$p\" && cmake --build --preset \"$p\" --parallel; \
    done && \
    cmake --build --preset web-scalar --target web_package && \
    cmake --build --preset web-scalar --target web_verify && \
    cmake --build --preset web-scalar-gsap --target pages_package && \
    cmake --build --preset web-scalar-gsap --target web_verify && \
    (cd _site/wasm && sha256sum -c SHA256SUMS) && \
    echo '[web-test] PASS (Node-free WASM Scalar+SIMD128 & Pages verified)'"]

# ---------------------------------------------------------------------------
# Stage 5: preview (Loopback static server under /gpui-c/ with application/wasm)
# ---------------------------------------------------------------------------
FROM web-test AS preview-builder
USER gpui
RUN GPUI_OFFLINE=1 ./scripts/prepare_deps.sh && ./scripts/verify_deps.sh && \
    for p in web-scalar-gsap web-simd128-gsap; do \
        cmake --preset "$p" && cmake --build --preset "$p" --parallel; \
    done && \
    cmake --build --preset web-scalar-gsap --target pages_package

FROM ${UBUNTU_IMAGE} AS preview
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update -qq && apt-get install -y -qq --no-install-recommends python3 \
    && rm -rf /var/lib/apt/lists/* \
    && useradd -m -u 10001 -s /bin/bash gpui
WORKDIR /srv/gpui-c
COPY --from=preview-builder --chown=gpui:gpui /src/_site /srv/gpui-c/_site
COPY --from=preview-builder --chown=gpui:gpui /src/scripts/serve_static.py /srv/gpui-c/serve_static.py
USER gpui
EXPOSE 8787
CMD ["python3", "/srv/gpui-c/serve_static.py", "--dir", "/srv/gpui-c/_site", "--prefix", "/gpui-c/", "--host", "0.0.0.0", "--port", "8787"]

# ---------------------------------------------------------------------------
# Stage 6: android-build (Requires locally provisioned, licensed Android SDK/NDK mount)
# ---------------------------------------------------------------------------
FROM base AS android-build
RUN apt-get update -qq && apt-get install -y -qq --no-install-recommends \
    openjdk-21-jdk-headless \
    unzip \
    && rm -rf /var/lib/apt/lists/*
COPY --chown=gpui:gpui . /src
USER gpui
ENV ANDROID_SDK_ROOT=/opt/android-sdk
CMD ["bash", "-lc", "\
    set -euo pipefail && \
    if [ ! -d \"${ANDROID_SDK_ROOT}/ndk\" ]; then \
        echo 'BLOCKED: Mount a locally provisioned, licensed Android SDK/NDK at /opt/android-sdk (see LOCAL_TESTING.md).' >&2; \
        exit 2; \
    fi && \
    NDK_DIR=$(find \"${ANDROID_SDK_ROOT}/ndk\" -mindepth 1 -maxdepth 1 -type d | sort | tail -n1) && \
    for ABI in arm64-v8a x86_64; do \
        cmake -S /src/ports/android -B \"/tmp/build-android-${ABI}\" -G Ninja \
            -DCMAKE_TOOLCHAIN_FILE=\"${NDK_DIR}/build/cmake/android.toolchain.cmake\" \
            -DANDROID_ABI=\"${ABI}\" -DANDROID_PLATFORM=android-26 \
            -DGPUI_ENABLE_GSAP=ON -DGPUI_OFFLINE=ON && \
        cmake --build \"/tmp/build-android-${ABI}\" --parallel; \
    done && \
    echo '[android-build] PASS (arm64-v8a + x86_64 native libraries compiled with 16 KB page alignment)'"]
