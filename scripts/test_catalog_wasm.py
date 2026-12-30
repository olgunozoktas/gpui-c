"""Require both packaged renderers to reproduce all checked-in gallery frames."""
import argparse
from pathlib import Path

import render_catalog as catalog


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("package", type=Path)
    args = parser.parse_args()
    scenes, _ = catalog.inputs()
    expected = {scene["id"]: (catalog.PREVIEWS / (scene["id"] + ".png")).read_bytes()
                for scene in scenes}
    for variant in ("scalar", "simd128"):
        source, frames = catalog.render(args.package, scenes, f"gpui-c-{variant}.wasm")
        if frames != expected:
            changed = sorted(key for key in frames.keys() | expected.keys()
                             if frames.get(key) != expected.get(key))
            raise SystemExit(f"{variant} gallery mismatch {changed}")
        print(source["module"], source["sha256"], len(frames), "matches")


if __name__ == "__main__":
    main()
