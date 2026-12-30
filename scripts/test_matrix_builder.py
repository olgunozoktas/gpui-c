"""Check the local matrix loader against a pinned release without building WASM."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from prepare_dialog_matrix import PAGES, RELEASES, extract, historical_builder, verify_renderer


class MatrixBuilder(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.source = Path(temp.name) / "host"
        extract(RELEASES[0], self.source, "scripts/package_web.py")
        self.script = self.source / "scripts/package_web.py"

    def test_rejects_stale_or_missing_artifacts(self):
        site = self.source.parent / "site"
        extract(PAGES[0], site, "wasm")
        directory = site / "wasm"
        record = directory / "provenance.json"
        meta = verify_renderer(directory, RELEASES[0])
        with self.assertRaisesRegex(ValueError, "Wrong Pages release"):
            verify_renderer(directory, RELEASES[1])
        original = record.read_bytes()
        meta["artifacts"].pop("gpui-c.js")
        record.write_text(json.dumps(meta))
        with self.assertRaisesRegex(ValueError, "inventory"):
            verify_renderer(directory, RELEASES[0])
        record.write_bytes(original)
        for file in ("gpui-c.js", "gpui-c.d.ts", "gpui-c-scalar.wasm", "gpui-c-simd128.wasm"):
            artifact = directory / file
            data = artifact.read_bytes()
            artifact.write_bytes(data + b"x")
            with self.assertRaisesRegex(ValueError, "Digest mismatch"):
                verify_renderer(directory, RELEASES[0])
            artifact.write_bytes(data)

    def test_loads_archived_builder(self):
        builder = historical_builder(self.source)
        self.assertTrue(callable(builder))
        self.assertEqual(builder.__name__, "build_package")
        self.assertEqual(Path(builder.__code__.co_filename), self.script)

    def test_rejects_changed_bytes_before_execution(self):
        marker = self.source / "executed"
        with self.script.open("ab") as script:
            script.write(f"\nPath({str(marker)!r}).touch()\n".encode())
        with self.assertRaises(ValueError):
            historical_builder(self.source)
        self.assertFalse(marker.exists())


if __name__ == "__main__":
    unittest.main()
