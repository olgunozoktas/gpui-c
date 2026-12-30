"""Require both packaged renderers to reproduce the applicable gallery frames."""
import argparse
from pathlib import Path

import render_catalog as catalog


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("package", type=Path)
    parser.add_argument("--plain", action="store_true", help="Require a build without GSAP-C and skip its adapter")
    parser.add_argument("--direct", action="store_true", help="Use the optional explicit scene ABI")
    args = parser.parse_args()
    scenes, _ = catalog.inputs()
    if args.plain:
        scenes = [s for s in scenes if s["id"].split("/")[-1] != "gsap-adapter"]
    expected = {scene["id"]: (catalog.PREVIEWS / (scene["id"] + ".png")).read_bytes()
                for scene in scenes}
    for variant in ("scalar", "simd128"):
        source, frames = catalog.render(args.package, scenes, f"gpui-c-{variant}.wasm", gsap=not args.plain, direct=args.direct)
        if frames != expected:
            changed = sorted(key for key in frames.keys() | expected.keys()
                             if frames.get(key) != expected.get(key))
            raise SystemExit(f"{variant} gallery mismatch {changed}")
        print(source["module"], source["sha256"], len(frames), "matches")


if __name__ == "__main__":
    main()
