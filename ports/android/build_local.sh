#!/usr/bin/env bash
# Offline Linux test build using an existing SDK and NDK. No release signing.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
cd "$root"
sdk=${ANDROID_HOME:?Set ANDROID_HOME to the local SDK directory}
ndk=${ANDROID_NDK_HOME:-$sdk/ndk/27.2.12479018}
tools=$sdk/build-tools/35.0.0
platform=$sdk/platforms/android-35/android.jar
out=$root/build/android-local
mkdir -p "$out"
stage=$(mktemp -d "$out/stage.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
mkdir -p "$stage/classes" "$stage/assets" "$stage/dex"
cp src/text/ui_font.OFL.txt "$stage/assets/"
src=ports/android/app/src/main
for abi in arm64-v8a x86_64; do
    cmake -S ports/android -B "$out/$abi" -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
        -DANDROID_ABI="$abi" -DANDROID_PLATFORM=android-26 -DANDROID_STL=none \
        -DGPUI_ENABLE_GSAP=ON -DGPUI_OFFLINE=ON -DCMAKE_BUILD_TYPE=Release
    cmake --build "$out/$abi" --parallel 4 --target gpui_android_app
    mkdir -p "$stage/lib/$abi"
    "$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip" --strip-unneeded \
        "$out/$abi/libgpui_android_app.so" -o "$stage/lib/$abi/libgpui_android_app.so"
    "$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-readelf" -lW \
        "$stage/lib/$abi/libgpui_android_app.so" | awk '
        $1 == "LOAD" { segments++; if ($NF != "0x4000") bad=1 }
        END { exit (!segments || bad) }'
done
java -m jdk.compiler/com.sun.tools.javac.Main -proc:none -source 8 -target 8 -bootclasspath "$platform" \
    -d "$stage/classes" "$src/java/io/gpui/c/"*.java
"$tools/d8" --min-api 26 --lib "$platform" --output "$stage/dex" "$stage/classes/io/gpui/c/"*.class
sed 's/<manifest /<manifest package="io.gpui.c" /' "$src/AndroidManifest.xml" > "$stage/AndroidManifest.xml"
"$tools/aapt2" compile --dir "$src/res" -o "$stage/resources.zip"
"$tools/aapt2" link -I "$platform" --manifest "$stage/AndroidManifest.xml" \
    --min-sdk-version 26 --target-sdk-version 35 --version-code 1 --version-name 0.2.0 \
    -A "$stage/assets" -o "$stage/base.apk" "$stage/resources.zip"
python3 - "$stage" <<'PY'
from pathlib import Path
import sys, zipfile
stage = Path(sys.argv[1])
with zipfile.ZipFile(stage / "base.apk", "a", compression=zipfile.ZIP_STORED) as apk:
    apk.writestr(zipfile.ZipInfo("classes.dex"), (stage / "dex/classes.dex").read_bytes())
    for lib in sorted(stage.glob("lib/*/libgpui_android_app.so")):
        apk.writestr(zipfile.ZipInfo(lib.relative_to(stage).as_posix()), lib.read_bytes())
PY
"$tools/zipalign" -P 16 4 "$stage/base.apk" "$stage/aligned.apk"
"$tools/zipalign" -c -P 16 4 "$stage/aligned.apk"
mv "$stage/aligned.apk" "$out/gpui-c-unsigned.apk"
echo "$out/gpui-c-unsigned.apk"
