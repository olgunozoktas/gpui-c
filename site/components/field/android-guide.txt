# Android account sample · alpha

Open **GPUI-C** for the dashboard or **GPUI Account** for the offline
form. The original account intent extra still works. Use synthetic data.
The form sends no credentials and performs no authentication. Tap a field
to request the software keyboard. Next moves to the password and Done
validates. Hardware keyboard shortcuts remain available. Editing is limited
to the end of the field and the portable font's supported characters.
The form keeps only a password count. Accessibility exposes names, focus
and errors but omits both values. Real device verification is pending.

## Local build

The app Gradle project remains available. For the offline Linux x86-64
test build use CMake 3.25+, Ninja, Python 3, a JDK (tested with Java 21)
and a locally provisioned Android SDK. Set ANDROID_HOME to the absolute
SDK path with platforms/android-35, build-tools/35.0.0 and ndk/27.2.12479018.
ANDROID_NDK_HOME may override the NDK path. The pinned GSAP-C source must
already be available under deps/src/gsap-c. From the repository root run

```sh
ports/android/build_local.sh
```

The script uses local tools only. It builds C23 with GSAP enabled, compiles
Java against android.jar, packages both ABIs with the font notice and checks
16 KB ELF segment and APK alignment. The output is unsigned. Sign locally
using a dedicated test keystore before installing on a test device. The
following commands prompt for its password. Use a separate test profile
if another build with a different signing certificate is installed.

```sh
tools="$ANDROID_HOME/build-tools/35.0.0"
apk=build/android-local/gpui-c-test.apk
"$tools/apksigner" sign --ks "$TEST_KEYSTORE" --out "$apk" build/android-local/gpui-c-unsigned.apk
"$tools/apksigner" verify --verbose "$apk"
"$tools/zipalign" -c -P 16 4 "$apk"
adb install "$apk"
adb shell am start -S -n io.gpui.c/.GpuiActivity --ez account true
```

## Device checklist for #83 and #4

- Check both icons and the legacy intent extra.
- Exercise composition, backspace, Next and Done. Rotate with the keyboard
  open and check that delayed edits never reach another field.
- Tap Sign in with empty fields. Check email focus and two linked errors.
- With sample input exercise Tab, Shift+Tab, Turkish characters, Backspace,
  Enter and keypad Enter. Check that a successful validation resets the count.
- With TalkBack, inspect IDs 8301–8303 for field and button roles. Activate
  a field. Check its focus and linked validation error. Keep input out of logs.
- Rotate while holding the button, lift after rotation, then background and
  resume. A stale press must never submit. Check first paint and node bounds.
- Record OS, ABI, density, device or emulator, layout and accessibility
  results. Measure touch-to-display separately from the portable benchmark.
