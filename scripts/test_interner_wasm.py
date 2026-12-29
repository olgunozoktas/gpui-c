"""Link the string tests against the actual four freestanding library builds."""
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
        for target in ("scalar", "simd128"):
            for suffix in ("", "-gsap"):
                build = ROOT / "build" / f"web-{target}{suffix}"
                output = Path(tmp) / "check.wasm"
                subprocess.run([
                    "clang", "--target=wasm32-unknown-unknown", "-std=c23", "-O3",
                    "-nostdlib", "-mbulk-memory", "-msimd128" if target == "simd128" else "-mno-simd128",
                    "-Iinclude", "-Iwasm/include", "-DGPUI_WEB_BUILD=1",
                    "-Wl,--no-entry,--export=test_interner,--max-memory=268435456",
                    "tests/test_interner.c", build / "CMakeFiles/gpui_web_module.dir/wasm/wasm_libc.c.obj",
                    build / "libgpui_c.a", "-o", output,
                ], cwd=ROOT, check=True)
                page.evaluate(LOAD, ["test", encoded(output)])
                line = page.evaluate("() => test.test_interner()")
                if line:
                    raise ValueError(f"{build.name} test_interner.c:{line}")
                print(build.name, "PASS")
        browser.close()


if __name__ == "__main__":
    run()
