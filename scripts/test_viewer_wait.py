"""Offline integrity checks for the published wait comparison."""
from copy import deepcopy
import json
from pathlib import Path
import unittest

from viewer_report import wait_summary


class ViewerWait(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.data = json.loads((Path(__file__).resolve().parents[1] /
                               "reports/benchmarks/viewer-wait.json").read_text())

    def test_invalid(self):
        for change in (
            lambda d: d["contexts"].pop(),
            lambda d: d["contexts"].reverse(),
            lambda d: d["contexts"][0].update(additional_png_gets=1),
            lambda d: d["contexts"][1]["cycles"].pop(),
            lambda d: d["contexts"][0]["cycles"][0].update(kind="thumbnail"),
            lambda d: d["contexts"][0]["cycles"][0].update(task=1),
            lambda d: d["contexts"][-1]["cycles"][0].pop("task"),
            lambda d: d["contexts"][0]["cycles"][1].update(wait=float("inf")),
            lambda d: d["contexts"][1]["cycles"][2].update(layout=-1),
            lambda d: d["sha256"]["A"].update({"platforms/previews/button.png": "wrong"}),
        ):
            bad = deepcopy(self.data)
            change(bad)
            with self.assertRaises(ValueError):
                wait_summary(bad)

    def test_grouping(self):
        data = deepcopy(self.data)
        for ctx in data["contexts"]:
            for i, row in enumerate(ctx["cycles"]):
                row.update(wait=100 if i < 2 else 1, layout=1)
                if ctx["probe"]:
                    row.update(task=16)
        data["contexts"][0]["cycles"][2].update(wait=16, layout=34)
        data["contexts"][16]["cycles"][2].update(wait=16)
        stats = wait_summary(data)
        self.assertEqual(len(stats), 16)
        group = stats[False, "light", "A", "viewer"]
        self.assertEqual(group["p95"], 1)
        self.assertEqual(group["slow_opens"], [1, 0, 0, 0])
        self.assertEqual(group["slow_waits"], [1, 0, 0, 0])
        self.assertEqual(stats[True, "light", "A", "viewer"]["overlap"], 1)
        self.assertEqual(stats[False, "light", "A", "thumbnail"]["slow_waits"], [0]*4)


if __name__ == "__main__":
    unittest.main()
