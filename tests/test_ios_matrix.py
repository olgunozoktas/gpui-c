"""Exercise Simulator selection and cleanup offline, without touching real devices."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


def device(name, udid, state="Shutdown"):
    return {"name": name, "udid": udid, "state": state}


class IOSMatrixTest(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = root = Path(work.name)
        ios = root / "ports/ios"
        ios.mkdir(parents=True)
        script = Path("ports/ios/check_simulators.sh")
        shutil.copyfile(Path(__file__).resolve().parents[1] / script, root / script)
        (ios / "build_xcframework.sh").write_text('echo "build $GPUI_ENABLE_GSAP" >> calls\n')
        (ios / "run_account.sh").write_text('echo "run $*" >> calls\n[ "$FAIL" != "run $1" ]\n')
        (root / "xcodebuild").write_text("#!/bin/sh\necho Xcode\n")
        (root / "xcodebuild").chmod(0o755)
        (root / "xcrun").write_text("""#!/bin/sh
case "$*" in
    "--sdk iphonesimulator --show-sdk-version") echo 18.2 ;;
    "simctl list devices available -j") cat devices.json ;;
    *)
        echo "$*" >> calls
        [ "$FAIL" != "$2 $3" ] ;;
esac
""")
        (root / "xcrun").chmod(0o755)
        self.devices = {
            "iOS-18-3": [device("iPhone 16", "future")],
            "iOS-17-5": [device("iPhone 15", "older"), device("iPad Air", "pad")],
            "iOS-18-2": [device("iPhone 16", "busy", "Booted"),
                         device("iPad Pro", "occupied", "Booted"),
                         device("iPhone 16 Pro", "phone")],
            "iOS-15-5": [device("iPad mini", "obsolete")],
        }

    def check_matrix(self, fail=""):
        runtimes = {"com.apple.CoreSimulator.SimRuntime." + k: v for k, v in self.devices.items()}
        (self.root / "devices.json").write_text(json.dumps({"devices": runtimes}))
        result = subprocess.run(
            ["bash", "ports/ios/check_simulators.sh"], cwd=self.root,
            env={"PATH": str(self.root) + os.pathsep + os.defpath, "FAIL": fail},
            capture_output=True, text=True, timeout=10)
        return result, (self.root / "calls").read_text().splitlines()

    phone = ["build OFF", "simctl boot phone", "simctl bootstatus phone -b",
             "run phone smoke", "simctl shutdown phone"]

    def test_latest_compatible_shutdown_device_per_family(self):
        result, calls = self.check_matrix()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(calls, self.phone + ["simctl boot pad", "simctl bootstatus pad -b",
                                              "run pad smoke", "simctl shutdown pad"])

    def test_no_compatible_ipad(self):
        del self.devices["iOS-17-5"]
        result, calls = self.check_matrix()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("No shutdown iPad", result.stderr)
        self.assertEqual(calls, self.phone)

    def test_cleanup_only_after_successful_boot(self):
        for failure, expected in [
            ("boot phone", self.phone[:2]),
            ("bootstatus phone", self.phone[:3] + ["simctl shutdown phone"]),
            ("run phone", self.phone),
        ]:
            with self.subTest(failure=failure):
                (self.root / "calls").write_text("")
                result, calls = self.check_matrix(failure)
                self.assertNotEqual(result.returncode, 0)
                self.assertEqual(calls, expected)


if __name__ == "__main__":
    unittest.main()
