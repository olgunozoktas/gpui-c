"""Audit the committed samples without a display or a Vulkan installation."""
import json
from unittest import TestCase, main
from unittest.mock import patch

import desktop as d


class DesktopReport(TestCase):
    def test_samples(self):
        report = json.loads((d.HERE.parents[1] / "reports/benchmarks/desktop.json").read_text())
        pairs = report["rounds"]
        self.assertEqual(report["crates"]["gpui"], "0.3.0")
        self.assertEqual(report["warmup"], d.WARMUP)
        self.assertEqual(len(pairs), 8)
        self.assertEqual(report["summary"], d.summary(pairs))
        validation = report["validation"]
        self.assertEqual(validation["rgba_bytes"], d.FRAMES * 640 * 480 * 4)
        self.assertEqual(len(validation["glyph_checksums"]), d.FRAMES * len(d.TEXT))
        for i, pair in enumerate(pairs):
            self.assertEqual(next(iter(pair)), ("c", "rust")[i % 2])
            for key, samples in pair.items():
                for name in (*d.TEXT, "pass", *(("simd", "vulkan") if key == "c" else ("raster",))):
                    self.assertEqual(len(samples[name]), d.FRAMES)
                    self.assertGreater(min(samples[name]), 0)
                self.assertEqual(len(samples["map"]), 3)
                self.assertEqual(len(samples["paint"]), 3)
                for a, b in zip(samples["map"], samples["paint"]):
                    self.assertTrue(0 < a <= b)
                for name in d.MEMORY:
                    rss = samples[name + "_rss"]
                    self.assertEqual(samples[name], [rss["after_kib"] - rss["before_kib"]])
                    self.assertEqual(rss["rows"], int(name.split("_")[1]))
                    self.assertEqual(rss["checksum"], pair["c"][name + "_rss"]["checksum"])

    def test_incomplete_or_stale(self):
        with patch.object(d, "run", return_value=b"text_repeat 0 3392 45 123 0\n"):
            with self.assertRaises(ValueError):
                d.text_trace("probe")
        stale = "".join(f"raster {i} 42 500\n" for i in range(d.FRAMES))
        with patch.object(d, "run", return_value=stale.encode()):
            with self.assertRaises(ValueError):
                d.raster("probe")

    def test_pixel_difference(self):
        pixels = bytes(640 * 480 * 4)
        with patch.object(d, "FRAMES", 1), patch.object(
                d, "run", side_effect=[pixels, pixels, b"x" + pixels[1:]]):
            with self.assertRaisesRegex(ValueError, "1 different channels"):
                d.verify()


if __name__ == "__main__":
    main()
