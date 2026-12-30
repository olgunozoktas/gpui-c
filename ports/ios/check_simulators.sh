#!/usr/bin/env bash
# Use only on a disposable runner. Leave existing booted devices alone.
set -euo pipefail
cd "$(dirname "$0")/../.."
sdk=$(xcrun --sdk iphonesimulator --show-sdk-version)
echo "::notice::$(xcodebuild -version | tr '\n' ' ') $(uname -m) Simulator SDK $sdk"
GPUI_ENABLE_GSAP=OFF bash ports/ios/build_xcframework.sh
for family in iPhone iPad; do
    device=$(xcrun simctl list devices available -j | python3 -c '
import json, re, sys
family, sdk = sys.argv[1:]
limit = tuple(map(int, sdk.split(".")[:2]))
options = []
for runtime, devices in json.load(sys.stdin)["devices"].items():
    match = re.search(r"\.iOS-(\d+)-(\d+)$", runtime)
    if not match:
        continue
    version = tuple(map(int, match.groups()))
    if not (16, 0) <= version <= limit:
        continue
    for d in devices:
        if d["state"] == "Shutdown" and d["name"].startswith(family):
            options.append((version, d))
if not options:
    sys.exit("No shutdown " + family + " simulator for SDK " + sdk)
version, device = max(options, key=lambda pair: pair[0])
print(device["udid"], device["name"], "iOS", ".".join(map(str,version)))
' "$family" "$sdk")
    udid=${device%% *}
    xcrun simctl boot "$udid"
    trap 'xcrun simctl shutdown "$udid" || true' EXIT
    xcrun simctl bootstatus "$udid" -b
    bash ports/ios/run_account.sh "$udid" smoke
    echo "::notice::${device#* } account callbacks passed ($(uname -m))"
    if [[ -n "${GPUI_CAPTURE_DIR:-}" ]]; then
        mkdir -p "$GPUI_CAPTURE_DIR"
        for theme in light dark; do
            bash ports/ios/run_account.sh "$udid" "$theme" "$GPUI_CAPTURE_DIR/$family-$theme.png"
        done
    fi
    xcrun simctl shutdown "$udid"
    trap - EXIT
done
