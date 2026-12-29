"""Check the pinned preinclude and both package profiles without touching build outputs."""
import json
from pathlib import Path
import tempfile
import unittest

from gsap_profile import main
from package_web import verify_profile

ROOT = Path(__file__).resolve().parents[1]
DIGEST = json.loads((ROOT / "deps/manifest.json").read_text())["dependencies"][0]["compact_header_sha256"]


class ProfileTests(unittest.TestCase):
    def test_fresh_and_stale(self):
        with tempfile.TemporaryDirectory() as folder:
            header = Path(folder) / "profile.h"
            main("generate", header, DIGEST)
            main("verify", header, DIGEST)
            with self.assertRaises(SystemExit):
                main("generate", header, "0" * 64)
            header.write_bytes(header.read_bytes() + b"\n")
            with self.assertRaises(SystemExit):
                main("verify", header, DIGEST)

    def test_package_pair(self):
        compact = dict(gsap_profile=DIGEST)
        stock = dict(gsap_profile="stock")
        off = dict(gsap_profile="disabled")
        for enabled, meta in ((True, compact), (True, stock), (False, off)):
            verify_profile(ROOT, enabled, meta, meta)
        for other in (stock, off, {}, dict(gsap_profile="unknown")):
            with self.assertRaises(SystemExit):
                verify_profile(ROOT, True, compact, other)
        with self.assertRaises(SystemExit):
            verify_profile(ROOT, False, compact, compact)


if __name__ == "__main__":
    unittest.main()
