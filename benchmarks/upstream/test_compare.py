"""Check the published sample set without building GPUI."""
import json
import unittest

from compare import FRAMES, NAMES, ROOT, WARMUP, parse, summarize


class PublishedTraces(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.data = json.loads((ROOT / "reports/benchmarks/upstream.json").read_text())

    def test_recompute(self):
        d = self.data
        rounds = d["rounds_ns"]
        self.assertEqual((len(rounds), d["warmup"], d["frames"]), (8, WARMUP, FRAMES))
        for i, pair in enumerate(rounds):
            self.assertEqual(list(pair), ["c", "rust"] if not i % 2 else ["rust", "c"])
            for times in pair.values():
                for key in NAMES:
                    self.assertEqual(len(times[key]), FRAMES)
                    self.assertGreater(min(times[key]), 0)
        for name in NAMES:
            self.assertEqual(summarize(rounds, name), d["summary"][name])

    def test_anchor_oracle_and_failure_cases(self):
        data = self.data["checksums"]
        lines = [f"{name} {i} {value} 1" for name in NAMES for i, value in enumerate(data[name])]
        self.assertEqual(parse("\n".join(lines))[1], data)
        for invalid in (lines[:-1], lines + lines[:1], ["open 0 0 1"] + lines[1:]):
            with self.assertRaises(ValueError):
                parse("\n".join(invalid))


if __name__ == "__main__":
    unittest.main()
