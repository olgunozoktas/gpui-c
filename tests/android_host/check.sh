#!/usr/bin/env bash
# Exercise JNI calls with a real JVM and a simulated native surface on Linux.
set -euo pipefail
cd "$(dirname "$0")/../.."
ndk=${ANDROID_NDK_HOME:-${ANDROID_HOME:?Set ANDROID_HOME}/ndk/27.2.12479018}
d=$(mktemp -d)
trap 'rm -rf -- "$d"' EXIT
cp "$ndk/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/include/jni.h" "$d/"
cmake --preset release -B "$d/build" -DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=TRUE -DGPUI_ENABLE_GSAP=OFF
cmake --build "$d/build" --target gpui_c_static -j4
gcc -std=c2x -shared -fPIC -O2 -I"$d" -Itests/android_host -Iinclude -Iexamples -Iports/android \
    -D__ANDROID__ ports/android/app/src/main/cpp/jni_bridge.c src/platform/platform_android.c \
    examples/animated_dashboard_scene.c examples/account.c "$d/build/libgpui_c.a" \
    -lm -pthread -o "$d/libgpui_android_app.so"
# Use the Activity native declarations. The synthetic Surface is a JVM Object.
{
    echo 'package io.gpui.c; public class GpuiActivity {'
    echo 'static {System.loadLibrary("gpui_android_app");}'
    grep 'private static native ' ports/android/app/src/main/java/io/gpui/c/GpuiActivity.java |
        sed 's/Surface surface/Object surface/'
    cat tests/android_host/body.java.in
} > "$d/GpuiActivity.java"
java -m jdk.compiler/com.sun.tools.javac.Main -d "$d" "$d/GpuiActivity.java" ports/android/app/src/main/java/io/gpui/c/ImeTail.java
java -ea -Xcheck:jni -Djava.library.path="$d" -cp "$d" io.gpui.c.GpuiActivity
