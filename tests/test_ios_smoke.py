"""Exercise the Simulator launcher's marker protocol without Xcode or UIKit."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class IOSSmokeTest(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = root = Path(work.name)
        script = Path("ports/ios/run_account.sh")
        (root / script.parent).mkdir(parents=True)
        shutil.copyfile(Path(__file__).resolve().parents[1] / script, root / script)
        framework = root / "dist/ios/GpuiC.xcframework"
        lib = framework / "ios-arm64_x86_64-simulator/libgpui_c.a"
        lib.parent.mkdir(parents=True)
        lib.touch()
        (framework / "ui_font.OFL.txt").touch()
        (root / "app data/tmp").mkdir(parents=True)

        def mock(name, body):
            path = root / name
            path.write_text("#!/bin/sh\nset -eu\n" + body + "\n")
            path.chmod(0o755)

        mock("codesign", "exit 0")
        mock("sleep", "exit 0")
        mock("uuidgen", "echo 12345678-1234-4321-ABCD-0123456789AB")
        mock("xcrun", r"""
case "$*" in
    "--sdk iphonesimulator --show-sdk-path") echo /mock/sdk ;;
    "--sdk iphonesimulator clang "*" ports/ios/GpuiAccount.m "*) printf '%s\n' "$@" > clang.args ;;
    "--sdk iphonesimulator clang "*|"simctl install booted "*) ;;
    "simctl launch --terminate-running-process booted $BUNDLE")
        token=${SIMCTL_CHILD_GPUI_SMOKE_TOKEN:?}
        marker="app data/tmp/account-smoke"
        if [ "$BUNDLE" = io.gpui.account.capture ] && [ "$SCENARIO" != missing_png ]; then
            printf '\211PNG\r\n\032\n' > "app data/tmp/account.png"
        fi
        case "$SCENARIO" in
            exact|missing_png) printf '%s' "$token" > "$marker" ;;
            newline) printf '%s\n' "$token" > "$marker" ;;
            multiline) printf 'old\n%s\n' "$token" > "$marker" ;;
            stale) printf 'previous-run' > "$marker" ;;
            missing) ;;
        esac ;;
    "simctl get_app_container booted $BUNDLE data") echo "$PWD/app data" ;;
    *) exit 2 ;;
esac
""")

    def launch(self, scenario, mode="smoke", *args):
        bundle = "io.gpui.account.smoke" if mode == "smoke" else "io.gpui.account.capture"
        return subprocess.run(
            ["bash", "ports/ios/run_account.sh", "booted", mode, *args],
            cwd=self.root, capture_output=True, text=True, timeout=10,
            env={"PATH": str(self.root) + os.pathsep + os.defpath,
                 "SCENARIO": scenario, "BUNDLE": bundle})

    def test_exact_marker_without_newline(self):
        result = self.launch("exact")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("smoke passed", result.stdout)

    def test_reject_invalid_markers(self):
        for scenario in ("missing", "stale", "multiline"):
            with self.subTest(scenario=scenario):
                result = self.launch(scenario)
                self.assertEqual(result.returncode, 1, result.stdout)
                self.assertIn("did not reach validation success", result.stderr)

    def test_capture_copies_png(self):
        for mode, capture in (("light", 1), ("dark", 2)):
            with self.subTest(mode=mode):
                output = self.root / f"account {mode}.png"
                result = self.launch("exact", mode, output)
                self.assertEqual(result.returncode, 0, result.stderr)
                args = (self.root / "clang.args").read_text().splitlines()
                self.assertIn(f"-DGPUI_ACCOUNT_CAPTURE={capture}", args)
                self.assertIn("-DGPUI_ACCOUNT_SMOKE=0", args)
                self.assertEqual(output.read_bytes(), b"\x89PNG\r\n\x1a\n")

    def test_capture_rejects_invalid_marker_before_copy(self):
        for scenario in ("stale", "multiline", "newline"):
            with self.subTest(scenario=scenario):
                output = self.root / f"{scenario}.png"
                result = self.launch(scenario, "dark", output)
                self.assertEqual(result.returncode, 1, result.stderr)
                self.assertFalse(output.exists())

    def test_capture_requires_png(self):
        output = self.root / "missing.png"
        result = self.launch("missing_png", "light", output)
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertFalse(output.exists())

    def test_capture_requires_output_path(self):
        result = self.launch("exact", "light")
        self.assertEqual(result.returncode, 2, result.stderr)
        self.assertIn("PNG output path", result.stderr)


if __name__ == "__main__":
    unittest.main()
