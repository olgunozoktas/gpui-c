#!/usr/bin/env bash
# Build and launch a local simulator app from the packaged XCFramework.
set -euo pipefail
cd "$(dirname "$0")/../.."
device=${1:-booted}
mode=${2:-interactive}
case "$mode" in interactive|smoke) ;;
    light|dark) test -n "${3:-}" || { echo "Specify a PNG output path" >&2; exit 2; } ;;
    *) echo "Use interactive, smoke, light or dark" >&2; exit 2;; esac
framework=dist/ios/GpuiC.xcframework
lib="$framework/ios-arm64_x86_64-simulator/libgpui_c.a"
test -f "$lib" || { echo "Build ports/ios/build_xcframework.sh first" >&2; exit 2; }
bundle=io.gpui.account
smoke=0
capture=0
if [[ "$mode" == smoke ]]; then
    bundle="$bundle.smoke"
    smoke=1
elif [[ "$mode" != interactive ]]; then
    bundle="$bundle.capture"
    capture=1
    if [[ "$mode" == dark ]]; then capture=2; fi
fi
mkdir -p build/ios-account
app="$(mktemp -d build/ios-account/run.XXXXXXXX)/Account.app"
mkdir "$app"
cp "$framework/ui_font.OFL.txt" "$app/"
cat >"$app/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict>
<key>CFBundleIdentifier</key><string>$bundle</string>
<key>CFBundleExecutable</key><string>Account</string>
<key>CFBundleName</key><string>GPUI Account</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>0.1</string>
<key>CFBundleVersion</key><string>1</string>
<key>UILaunchScreen</key><dict/>
<key>UIDeviceFamily</key><array><integer>1</integer><integer>2</integer></array>
</dict></plist>
PLIST
sdk=$(xcrun --sdk iphonesimulator --show-sdk-path)
target="$(uname -m)-apple-ios${GPUI_IOS_DEPLOYMENT_TARGET:-16.0}-simulator"
xcrun --sdk iphonesimulator clang -std=c2x -O2 -target "$target" -isysroot "$sdk" \
    -Iinclude -Iexamples -c examples/account.c -o "$app/../account.o"
xcrun --sdk iphonesimulator clang -std=c2x -O2 -fobjc-arc -target "$target" -isysroot "$sdk" \
    -Iinclude -Iexamples -DGPUI_ACCOUNT_CAPTURE="$capture" -DGPUI_ACCOUNT_SMOKE="$smoke" ports/ios/GpuiAccount.m "$app/../account.o" "$lib" \
    -framework UIKit -framework CoreGraphics -framework Foundation -framework QuartzCore -o "$app/Account"
codesign --force --sign - "$app"
xcrun simctl install "$device" "$app"
if [[ "$mode" != interactive ]]; then
    token=$(uuidgen)
    SIMCTL_CHILD_GPUI_SMOKE_TOKEN="$token" xcrun simctl launch --terminate-running-process "$device" "$bundle"
    data=$(xcrun simctl get_app_container "$device" "$bundle" data)
    for ((i=0;i<60;i++)); do
        if printf '%s' "$token" | cmp -s - "$data/tmp/account-smoke" 2>/dev/null; then
            if ((capture)); then
                test -s "$data/tmp/account.png" || exit 1
                cp "$data/tmp/account.png" "$3"
                echo "GPUI Account $mode capture saved"
            else
                echo "GPUI Account simulator smoke passed"
            fi
            exit 0
        fi
        sleep 1
    done
    echo "Account smoke did not reach validation success" >&2
    exit 1
fi
xcrun simctl launch --terminate-running-process "$device" "$bundle"
