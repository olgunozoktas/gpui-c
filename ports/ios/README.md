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
and ran the synthetic test in arm64 iPhone and iPad simulators. Hardware,
Intel execution, physical key input and VoiceOver remain unverified.
