"""Generate a pinned, build-local preinclude for GPUI's private GSAP translation units."""
import hashlib
from pathlib import Path
import re
import sys

# These three registration APIs are never exposed or invoked by the adapter.
# Keep one entry to preserve valid C arrays and leave segment limits untouched.
REGISTRIES = {
    "gsap_ease.h": b"GSAP_MAX_CUSTOM_EASES",
    "gsap_plugins.h": b"GSAP_MAX_MOTION_PATHS",
    "gsap_morphsvg.h": b"GSAP_MORPH_MAX_SHAPES",
}


def profile(include):
    # Direct ../include paths in upstream C files make -I overrides insufficient.
    # Use the original include guards, and rename private functions even for
    # static archives, where hidden visibility alone does not isolate symbols.
    source = {p.name: p.read_bytes() for p in sorted(include.glob("gsap*.h"))}
    names = set(re.findall(rb"\b(gsap_\w+)\s*\(", b"\n".join(source.values())))
    result = [b"#define " + n + b" gpui_private_" + n for n in sorted(names)]
    for header, key in REGISTRIES.items():
        text, count = re.subn(rb"(?m)^#define +" + key + rb" +64$",
                              b"#define " + key + b" 1", source[header])
        if count != 1:
            raise ValueError(f"Unexpected registry declaration in {header}")
        result.append(text)
    return b"\n".join(result) + b"\n"


def main(mode, output, digest):
    data = profile(Path(__file__).resolve().parents[1] / "deps/src/gsap-c/include")
    if hashlib.sha256(data).hexdigest() != digest:
        sys.exit("Private GSAP profile digest mismatch")
    path = Path(output)
    if path.is_symlink() or (path.exists() and (not path.is_file() or path.stat().st_nlink != 1)):
        sys.exit("Expected a regular build-local header")
    if mode == "generate" and (not path.exists() or path.read_bytes() != data):
        path.write_bytes(data)
    if path.read_bytes() != data:
        sys.exit("Private GSAP header changed after configuration")


if __name__ == "__main__":
    main(*sys.argv[1:])
