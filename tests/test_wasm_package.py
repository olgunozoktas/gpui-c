"""A stale module must fail packaging before an existing distribution is touched."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


class PackageTest(unittest.TestCase):
    def test_stale_binary(self):
        with tempfile.TemporaryDirectory() as work:
            root = Path(work)
            output = root / "output"
            output.mkdir()
            marker = output / "keep"
            marker.write_text("prior build")
            modules = [root / "scalar.wasm", root / "simd.wasm"]
            for module in modules:
                module.write_bytes(b"original")
                digest = hashlib.sha256(module.read_bytes()).hexdigest()
                Path(str(module) + ".meta.json").write_text(json.dumps({"sha256": digest}))
            modules[1].write_bytes(b"changed")
            script = Path(__file__).resolve().parents[1] / "scripts/package_web.py"
            result = subprocess.run(
                [sys.executable, script, "package", "--root", root, "--out-dir", output,
                 "--scalar-wasm", modules[0], "--simd-wasm", modules[1]],
                capture_output=True, text=True, check=False)
            self.assertEqual(result.returncode, 2)
            self.assertIn("stale or missing build digest", result.stderr)
            self.assertEqual(marker.read_text(), "prior build")


if __name__ == "__main__":
    unittest.main()
