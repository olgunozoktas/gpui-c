# Native font notice

Ship [ui_font.OFL.txt](../src/text/ui_font.OFL.txt) with native distributions
that include the embedded Noto Sans glyph masks. Keep the copyright line
and full SIL Open Font License together.

- Android Gradle builds stage the notice at `assets/ui_font.OFL.txt` in the APK.
  If you distribute the native library separately, include the notice with it.
- The macOS universal app script copies the notice into `Contents/Resources`.
- The iOS build script puts the notice at the root of `GpuiC.xcframework`.
  Linking a static library does not copy resources into the app. Add
  `ui_font.OFL.txt` from the framework to the app target's **Copy Bundle
  Resources** phase before signing.

From the repository root, compare each built artifact with the source on
its build host. Set `IOS_APP` to the path of the consuming app bundle.

```sh
notice=src/text/ui_font.OFL.txt
unzip -p ports/android/app/build/outputs/apk/debug/app-debug.apk assets/ui_font.OFL.txt | cmp "$notice" -
cmp "$notice" dist/macos/GPUI-C.app/Contents/Resources/ui_font.OFL.txt
cmp "$notice" dist/ios/GpuiC.xcframework/ui_font.OFL.txt
cmp "$notice" "$IOS_APP/ui_font.OFL.txt"
```
