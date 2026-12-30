"""Offline validation for the paired platform viewer report."""
from copy import deepcopy
import json
from pathlib import Path
import unittest

from viewer_report import factors, schedule, summary


class ViewerPairs(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.data = json.loads((Path(__file__).resolve().parents[1] /
                               "reports/benchmarks/viewer-pairs.json").read_text())

    def test_design(self):
        for count in (0, 1, 3):
            with self.assertRaises(ValueError):
                list(schedule(count))
        plan = list(schedule(12))
        for theme in ("dark", "light"):
            self.assertEqual([o for _, t, o in plan if t == theme], ["AB", "BA"] * 6)

    def test_failures(self):
        for mutation in (
            lambda d: d["pairs"].pop(),
            lambda d: d["pairs"].reverse(),
            lambda d: d["pairs"][0].update(order="BA"),
            lambda d: d["pairs"][1]["A"].update(additional_png_gets=1),
            lambda d: d["sha256"]["B"].update({"platforms/catalog.css": "stale"}),
            lambda d: d["pairs"][1]["B"]["open_layout_ms"].update(first=1e9),
            lambda d: d["pairs"][1]["B"]["close_event_ms"].update(first=float("nan")),
            lambda d: d["pairs"][1]["B"]["close_sync_ms"]["samples"].pop(),
            lambda d: d["pairs"][1]["A"]["open_decode_ms"].update(median=-1),
        ):
            bad = deepcopy(self.data)
            mutation(bad)
            with self.assertRaises(ValueError):
                summary(bad)

    def test_factors(self):
        data = json.loads((Path(__file__).resolve().parents[1] /
                           "reports/benchmarks/viewer-factors.json").read_text())
        self.assertEqual(set(factors(data)), {"GF", "G", "F", "none"})
        bad = deepcopy(data)
        bad["sessions"].reverse()
        with self.assertRaises(ValueError):
            factors(bad)
        bad = deepcopy(data)
        bad["sha256"]["G"] = bad["sha256"]["GF"]
        with self.assertRaises(ValueError):
            factors(bad)

    def test_paired_medians(self):
        data = deepcopy(self.data)
        for pair in data["pairs"]:
            for arm, delays in (("A", [10, 20, 70]), ("B", [60, 21, 72])):
                t = pair[arm]
                t["open_layout_ms"]["first"] = 1
                t["open_decode_ms"]["first"] = delays[pair["round"] % 3]
        first = summary(data)["dark"]["open_decode_ms"]["first"]
        self.assertEqual((first["A"], first["B"], first["paired_delta"]), (20, 60, 2))


if __name__ == "__main__":
    unittest.main()
