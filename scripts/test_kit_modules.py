"""Exercise propagation, deterministic builds and rejected graph shapes."""
import tempfile
from pathlib import Path

from kit_modules import MODULES, compile_modules
from verify_kit import KIT, verify


def main():
    verify()
    output, urls = compile_modules(KIT)
    assert (output, urls) == compile_modules(KIT, reversed(MODULES))
    with tempfile.TemporaryDirectory() as tmp:
        base = Path(tmp)
        for name in MODULES:
            (base / name).write_bytes((KIT / name).read_bytes())
        for name, affected in (
            ("agent.js", set(MODULES)),
            ("shell.js", {"shell.js", "account.js", "settings.js", "invitations.js"}),
            ("scale-base.js", {"scale-base.js", "rating.js", "range-slider.js", "scales.js"}),
            ("rating.js", {"rating.js", "scales.js"}),
            ("range-slider.js", {"range-slider.js", "scales.js"}),
            ("account.js", {"account.js"}),
        ):
            source = (KIT / name).read_bytes()
            (base / name).write_bytes(source + b"\n// changed\n")
            _, changed = compile_modules(base)
            assert {k for k in urls if urls[k] != changed[k]} == affected
            (base / name).write_bytes(source)
        for invalid in ('import {x} from "./account.js";', 'import {x} from "./missing.js";',
                        'import("./agent.js");', 'export {x} from "./agent.js";'):
            (base / "account.js").write_text(invalid)
            try:
                compile_modules(base)
            except ValueError:
                continue
            raise AssertionError(invalid)
    print(f"{len(urls)} modules verified")


if __name__ == "__main__":
    main()
