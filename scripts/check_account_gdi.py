"""Compare a private Win32 --capture run against two independently verified X11 sets."""
import argparse
import hashlib
import json
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def compare(raw, embedded, binary, timings, output, wine):
    frames = []
    for theme in ("dark", "light"):
        for state in ("email", "password", "errors"):
            name = f"{state}-{theme}.png"
            reference = ROOT / "docs/linux" / name
            data = (raw / f"{state}-{theme}.rgba").read_bytes()
            if len(data) != 390 * 640 * 4 or data[3::4] != b"\xff" * (390 * 640):
                raise ValueError(f"Invalid Win32 frame {name}")
            with Image.open(embedded / name) as control, Image.open(reference) as system:
                if (control.size != (390, 640) or control.mode != "RGBA" or control.tobytes() != data
                        or system.size != control.size or system.mode != "RGBA"):
                    raise ValueError(f"Embedded X11 reference mismatch for {name}")
                pixels = system.tobytes()
            differing = sum(data[i:i+3] != pixels[i:i+3] for i in range(0, len(data), 4))
            frames.append(dict(name=name, rgba_sha256=hashlib.sha256(data).hexdigest(),
                               png_sha256=digest(embedded / name), linux_sha256=digest(reference),
                               system_differences=differing, embedded_differences=0, gdi_differences=0))
    if len({f["rgba_sha256"] for f in frames}) != 6:
        raise ValueError("Unexpected duplicate Win32 states")
    report = dict(wine=wine, binary_sha256=digest(binary), width=390, height=640, scale=1,
                  frames=frames, timings=json.loads(timings.read_text()),
                  scope="Wine on Xvfb. Client GDI RGB checked before dumping opaque software frames. "
                        "Tab timings stop at GDI submission and exclude capture and physical display.")
    output.write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("raw", "embedded", "binary", "timings", "output"):
        parser.add_argument(key, type=Path)
    parser.add_argument("--wine", required=True, help="Version from the isolated Wine run")
    compare(**vars(parser.parse_args()))
