"""Regression checks on the recorded three-revision trial."""
import json
import unittest
from pathlib import Path
from gsap_cache_report import cache_report, summarize


class Trial(unittest.TestCase):
    def setUp(self):
        path = Path(__file__).resolve().parents[1] / "reports/benchmarks/gsap-cache.json"
        self.data = json.loads(path.read_text())

    def test_results(self):
        results = list(summarize(self.data))
        self.assertEqual(len(results), 20)
        self.assertEqual([r[-1][0] for r in results if r[1] == "dashboard"], [3, 3])
        self.assertEqual([r[-1][0] for r in results if r[1] == "four"], [5, 6, 4])
        self.assertIn("3,602,560", cache_report(self.data))

    def test_repeated_order(self):
        self.data["visits"][1] = self.data["visits"][0]
        with self.assertRaises(ValueError):
            cache_report(self.data)

    def test_detect_mismatch(self):
        self.data["visits"][3]["results"]["scalar"]["four"]["cache"][1] += 1
        with self.assertRaises(ValueError):
            cache_report(self.data)


if __name__ == "__main__":
    unittest.main()
