"""Replay the checked-in report without rebuilding the diagnostic modules."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from switch_profile import ROOT, report


class ProfileTests(unittest.TestCase):
    def setUp(self):
        temporary = TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.directory = Path(temporary.name)
        self.raw = self.directory / "raw"
        self.raw.mkdir()
        data = ROOT / "reports/benchmarks/switch-profile.json"
        self.saved = json.loads(data.read_text())
        metadata = {key:self.saved[key] for key in ("cpu","logical_cpu","node")}
        (self.raw / "environment.json").write_text(json.dumps(metadata))
        for i,row in enumerate(self.saved["processes"]):
            (self.raw / f"{i}.json").write_text(json.dumps(row))

    def test_replay(self):
        self.assertEqual(report(self.directory), self.saved)
        baseline = json.loads((ROOT / "reports/benchmarks/redraw-controls.json").read_text())
        for name, module in zip(baseline["order"],baseline["modules"],strict=True):
            self.assertEqual(self.saved["processes"][0]["runs"][name]["hash"],module["sha256"])

    def test_mixed_runs(self):
        row = self.saved["processes"][1]
        row["runs"]["new-scalar"]["hash"] = "different"
        (self.raw / "1.json").write_text(json.dumps(row))
        with self.assertRaisesRegex(ValueError,"Binary changed"):
            report(self.directory)

    def test_unbalanced_order(self):
        (self.raw / "1.json").write_bytes((self.raw / "0.json").read_bytes())
        with self.assertRaisesRegex(ValueError,"Unbalanced"):
            report(self.directory)


if __name__ == "__main__":
    unittest.main()
