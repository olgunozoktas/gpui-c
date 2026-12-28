#!/usr/bin/env python3
"""
Zero-Node.js Standalone Documentation Bundler for GPUI-C.
Inlines styles.css, app.js, gpui-c-simd128.wasm, gpui-c-scalar.wasm, and golden PNGs
into a single offline-capable HTML file with live WebAssembly execution.
"""
import base64
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SITE = ROOT / "docs" / "site"
WASM_DIST = ROOT / "wasm" / "dist"
GOLDEN = ROOT / "reports" / "golden"


def b64_file(path: pathlib.Path) -> str:
    return base64.b64encode(path.read_bytes()).decode("ascii")


def main() -> None:
    out_path = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else (SITE / "gpui-c-docs-standalone.html")

    html = (SITE / "index.html").read_text(encoding="utf-8")
    css = (SITE / "styles.css").read_text(encoding="utf-8")
    js = (SITE / "app.js").read_text(encoding="utf-8")
    wasm_simd_b64 = b64_file(WASM_DIST / "gpui-c-simd128.wasm")
    wasm_scalar_b64 = b64_file(WASM_DIST / "gpui-c-scalar.wasm")
    png1_b64 = b64_file(GOLDEN / "dashboard_1280x720.png")
    png2_b64 = b64_file(GOLDEN / "e2e_dashboard.png")

    html = html.replace('<link rel="stylesheet" href="./styles.css">', f"<style>\n{css}\n</style>")
    html = html.replace('./golden/dashboard_1280x720.png', f"data:image/png;base64,{png1_b64}")
    html = html.replace('./golden/e2e_dashboard.png', f"data:image/png;base64,{png2_b64}")

    inline_wasm = (
        "<script>\n"
        f'window.__GPUI_WASM_SIMD128_B64__ = "{wasm_simd_b64}";\n'
        f'window.__GPUI_WASM_SCALAR_B64__ = "{wasm_scalar_b64}";\n'
        "</script>\n"
        f"<script>\n{js}\n</script>"
    )
    html = html.replace('<script src="./app.js"></script>', inline_wasm)

    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(html, encoding="utf-8")
    print(f"Wrote standalone offline docs + embedded live WASM: {out_path} ({out_path.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
