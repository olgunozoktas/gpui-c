"""Exercise the freestanding allocator in Chromium under a small test-only cap."""
from pathlib import Path
import shutil
import subprocess
import tempfile

from bench_gsap_pair import LOAD, encoded, sync_playwright

ROOT = Path(__file__).resolve().parents[1]


def run():
    with tempfile.TemporaryDirectory() as tmp, sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("chromium"))
        page = browser.new_page()
        failures = []
        for target, flag in (("scalar", "-mno-simd128"), ("simd128", "-msimd128")):
            output = Path(tmp) / "allocator.wasm"
            subprocess.run([
                "clang", "--target=wasm32-unknown-unknown", "-std=c23", "-O3",
                "-nostdlib", "-ffreestanding", "-mbulk-memory", flag, "-Iwasm/include",
                "-Wl,--no-entry,--export=test_allocator,--export=test_reuse,--export=test_growth,--export=test_merge",
                "-Wl,--initial-memory=262144,--max-memory=4194304",
                "tests/wasm_allocator.c", "wasm/wasm_libc.c", "-o", output,
            ], cwd=ROOT, check=True)
            for test in ("test_allocator", "test_reuse", "test_growth", "test_merge"):
                page.evaluate(LOAD, ["fixture", encoded(output)])
                line = page.evaluate("name => fixture[name]()", test)
                if line:
                    failures.append(f"{target} {test} tests/wasm_allocator.c:{line}")
                else:
                    print(target, test, "PASS")
        browser.close()
        if failures:
            raise ValueError("\n".join(failures))


if __name__ == "__main__":
    run()
