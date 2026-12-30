"""A stale module must fail packaging before an existing distribution is touched."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


class PackageTest(unittest.TestCase):
    def test_historical_revision(self):
        sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
        try:
            from package_web import verify_revision
        finally:
            sys.path.pop(0)
        for source in ("unknown", "a" * 40, "b" * 40 + "-dirty", "c" * 64):
            manifest = {"git_revision": source}
            sbom = manifest.copy()
            module = {"git_revision": source.removesuffix("-dirty")}
            prov = {"source_revision": source, "scalar_meta": module, "simd128_meta": module.copy()}
            verify_revision(manifest, prov, sbom)
            for record in (manifest, sbom, prov, module, prov["simd128_meta"]):
                key = "source_revision" if record is prov else "git_revision"
                previous = record[key]
                record[key] = "e" * 40
                with self.assertRaisesRegex(SystemExit, "revision"):
                    verify_revision(manifest, prov, sbom)
                record[key] = previous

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

    @unittest.skipUnless(shutil.which("git") and shutil.which("cmake"), "needs CMake and Git")
    def test_link_stamp(self):
        cmake = Path(__file__).resolve().parents[1] / "cmake"
        with tempfile.TemporaryDirectory() as work:
            root = Path(work)
            git = ["git", "-C", root, "-c", "user.name=Test", "-c", "user.email=test@example.org"]
            subprocess.run([*git, "init", "-q"], check=True)
            module = root / "test.wasm"
            module.write_bytes(b"test")
            metadata = root / "test.wasm.meta.json"
            stamp = root / "test.wasm.meta.json.revision"
            (root / "test.wasm.meta.json.in").write_text("{}")
            archive = root / "vendor"
            archive.mkdir()

            def sample(source):
                subprocess.run(["cmake", f"-DROOT={source}", f"-DSTAMP={stamp}",
                                "-P", cmake / "web_revision.cmake"], check=True)
                return stamp.read_text().strip()

            self.assertEqual(sample(archive), "unknown")
            previous = None
            for message in ("first", "second"):
                subprocess.run([*git, "commit", "-q", "--allow-empty", "--no-gpg-sign", "-m", message],
                               check=True)
                head = subprocess.check_output([*git, "rev-parse", "HEAD"], text=True).strip()
                self.assertEqual(sample(root), head)
                if previous:
                    self.assertEqual(json.loads(metadata.read_text())["git_revision"], previous)
                else:
                    self.assertFalse(metadata.exists())
                subprocess.run(["cmake", f"-DMODULE={module}", "-P", cmake / "wasm_metadata.cmake"],
                               check=True)
                self.assertEqual(json.loads(metadata.read_text())["git_revision"], head)
                os.utime(stamp, (1000000000, 1000000000))
                self.assertEqual(sample(root), head)
                self.assertEqual(stamp.stat().st_mtime, 1000000000)
                previous = head

    @unittest.skipUnless(shutil.which("git"), "revision checks need Git")
    def test_matching_stale_revisions(self):
        with tempfile.TemporaryDirectory() as work:
            root = Path(work)
            git = ["git", "-C", root, "-c", "user.name=Test", "-c", "user.email=test@example.org"]
            subprocess.run([*git, "init", "-q"], check=True)
            (root / "deps").mkdir()
            (root / "deps/manifest.json").write_text(json.dumps({
                "dependencies": [{"name": "gsap-c", "compact_header_sha256": "a" * 64}]
            }))
            subprocess.run([*git, "add", "deps/manifest.json"], check=True)
            subprocess.run([*git, "commit", "-q", "--no-gpg-sign", "-m", "build"], check=True)
            revision = subprocess.check_output([*git, "rev-parse", "HEAD"], text=True).strip()
            subprocess.run([*git, "commit", "-q", "--no-gpg-sign", "--allow-empty", "-m", "advance"], check=True)

            output = root / "output"
            output.mkdir()
            marker = output / "manifest.json"
            prior = '{"project": "gpui-c", "version": "prior"}'
            marker.write_text(prior)
            modules = [root / "scalar.wasm", root / "simd.wasm"]
            script = Path(__file__).resolve().parents[1] / "scripts/package_web.py"
            for enabled in (False, True):
                with self.subTest(gsap=enabled):
                    for module in modules:
                        module.write_bytes(module.name.encode())
                        Path(str(module) + ".meta.json").write_text(json.dumps({
                            "sha256": hashlib.sha256(module.read_bytes()).hexdigest(),
                            "git_revision": revision,
                            "gsap_enabled": enabled,
                            "gsap_profile": "stock" if enabled else "disabled",
                        }))
                    result = subprocess.run(
                        [sys.executable, script, "package", "--root", root, "--out-dir", output,
                         "--scalar-wasm", modules[0], "--simd-wasm", modules[1]],
                        capture_output=True, text=True, check=False)
                    self.assertEqual(result.returncode, 4, result.stderr)
                    self.assertIn("revision", result.stderr.lower())
                    self.assertIn("rebuild", result.stderr.lower())
                    self.assertEqual(list(output.iterdir()), [marker])
                    self.assertEqual(marker.read_text(), prior)


if __name__ == "__main__":
    unittest.main()
