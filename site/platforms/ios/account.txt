# UIKit examples for iOS and iPadOS

Both samples draw with GPUI-C. GpuiAppDelegate.m hosts the dashboard.
GpuiAccount.m is a separate executable with its own main function. It uses
examples/account.c and the mobile adapter shared with Android. Add only
one application entry point to a target.

## Build and launch

Use macOS with Xcode, an installed Simulator runtime, CMake 3.25 or newer
and Ninja. Start a simulator in Xcode. From the repository root run

```sh
GPUI_ENABLE_GSAP=OFF bash ports/ios/build_xcframework.sh
bash ports/ios/run_account.sh booted
```

The first command replaces the generated iOS build directories and creates
dist/ios/GpuiC.xcframework. For GSAP support first verify the pinned
dependency and use GPUI_ENABLE_GSAP=ON. The second command links the
simulator library, bundles ui_font.OFL.txt and installs the sample as
io.gpui.account. Pass a simulator UDID instead of booted if several are
running. This script does not install to hardware. Device builds need an
Xcode app target, appropriate signing and the font notice in Copy Bundle
Resources. The minimum deployment target is iOS 16.

## Try the form

Use synthetic data only. Start with Sign in to show both errors, then enter
sample@example.test, choose Next, enter eight sample characters and choose
Done. The form validates locally. No authentication request is made.
The C model stores the email and only a password character count. UIKit
supplies temporary text for editing. Neither field value is exported in
the accessibility snapshot. A storage or security guarantee for keyboards
and the OS is outside this sample.

- The keyboard uses UIKeyInput with separate, field-bound responders.
  The shared portable repertoire supports Turkish characters and tail
  deletion. A paste containing unsupported characters is rejected in full.
  Selection, marked text, predictive editing and cursor positioning are
  not implemented.
- The view uses point-sized buffers and a keyboard layout guide. Check
  visual sharpness, floating keyboards, rotation and split view on hardware.
- The accessibility identifiers use gpui.account. followed by the decimal
  C ID. Email 8301, password 8302 and submit 8303 support activation.
  Error labels 8304 and 8305 and success 8306 are read-only. Fields expose
  activation buttons with editing hints, not native UITextField semantics.
  Never put entered text into identifiers, hints, diagnostics or test logs.

## Exercise a disposable simulator

```sh
bash ports/ios/run_account.sh booted smoke
```

This builds a separate io.gpui.account.smoke target. It invokes the host
activation and keyboard callbacks with synthetic data, waits for a committed
success frame and checks for leaked values in the published elements.
It does not drive physical touches, the software keyboard or VoiceOver.
The script checks a per-run marker in the simulator app's temporary directory.
For portable tests use test_ios_account and bench_ios_account on Linux.

## Architecture checks

The build compiles arm64 and x86_64 Simulator libraries in separate build
directories so each uses its own SIMD implementation. It links the account
sample against each archive before combining the two Simulator slices.
The device library stays separate. If linking fails, check the target
architecture and the SIMD objects in that archive before packaging.

In [run 52718698605](https://github.com/olgunozoktas/gpui-c/actions/runs/52718698605)
Xcode 16.4 built without GSAP, linked the account app for arm64 and x86_64
and ran the synthetic test in arm64 iPhone and iPad simulators. The subsequent
[run 52723112263](https://github.com/olgunozoktas/gpui-c/actions/runs/52723112263)
at 5b4924f passed the stricter checks on four simulated devices.

| Host | Xcode | SDK and runtime | iPhone | iPad |
| --- | --- | --- | --- | --- |
| arm64 | 26.6 (17F113) | 26.5 | 17 Pro | Pro 13-inch (M5) |
| x86_64 | 16.4 (16F6) | 18.5 | 16 Pro | Pro 11-inch (M4) |

Hardware, physical key input and VoiceOver remain unverified.

## Test both device families

On a disposable Mac with Python 3 and shutdown iPhone and iPad simulators
installed, run the following from the repository root.

```sh
bash ports/ios/check_simulators.sh
```

This rebuilds the XCFramework without GSAP and picks the newest available
shutdown runtime per family between iOS 16 and the selected SDK. The script
boots each simulator, installs the synthetic test bundle and shuts the
simulator down after the check. Existing booted simulators are skipped.
A successful run records Xcode, SDK, host CPU, device names and runtime
versions. The UIKit account workflow runs the same script on two runner
types. Check the job notices for actual versions when the runner images
change.

The smoke test checks Turkish insertion and deletion independently. Before
Done it requires a published password field with eight characters in the
model. It checks labels, hints, identifiers and values for the synthetic
inputs through the success frame. Only a byte-for-byte match with the
current launch marker signals completion. These checks exercise programmatic
callbacks. Device keyboards, taps, VoiceOver and rendering quality require
separate testing.

## Capture the empty account view

On a disposable Mac, request the four reference frames when checking both
simulators. Use a new output directory for each run. Inspect all four images
before publication and retain the exact source revision and runtime.

```sh
GPUI_CAPTURE_DIR="$(mktemp -d)"
export GPUI_CAPTURE_DIR
bash ports/ios/check_simulators.sh
printf '%s\n' "$GPUI_CAPTURE_DIR"
```

For a single booted simulator after building the framework, use
`bash ports/ios/run_account.sh booted light /tmp/account-light.png` or the
dark equivalent. Use one launcher at a time on a given simulator. The
capture bundle shares a container between launches and terminates the
previous capture instance. The caller supplies the output path and any
existing file there is replaced on success.

The separate capture bundle disables touch input and checks that the
fields are empty before drawing the app view into a UIKit image renderer
at one pixel per point. It omits the rest of the screen, status bar and
keyboard. The smoke bundle runs independently with synthetic data. The
ordinary app does not write frames. Do not use Simulator reference frames
to assess physical display sharpness or OS keyboard behavior.

[Reference run 52741544108](https://github.com/olgunozoktas/gpui-c/actions/runs/52741544108)
used b569797, Xcode 16.4 and Intel Simulator 18.5 with GSAP off. The four
reviewed PNGs in docs/ios show iPhone 16 Pro (402 × 778) and iPad Pro
11-inch M4 (834 × 1161) in both appearances. The PNG data was losslessly
recompressed for transfer. These captures predate OPT-15.
