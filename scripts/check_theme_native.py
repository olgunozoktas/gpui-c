#!/usr/bin/env python3
"""Compare the compiled GPUI theme constructors with the UI Kit's default CSS."""
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SELECTORS = {"light": ".gk", "dark": ".gk[data-mode=dark]"}

PROBE = r"""
#include <stdio.h>
#include "gpui/kit.h"

static void color(const char *field, uint32_t rgba) {
    printf("%s #%02x%02x%02x%s\n", field, rgba & 255U, (rgba >> 8) & 255U,
           (rgba >> 16) & 255U, (rgba >> 24) == 255U ? "" : " (nonopaque)");
}

static void dump(gpui_theme_t t) {
#define COLOR(field) color(#field, t.field)
#define SIZE(field) printf(#field " %.9gpx\n", t.field)

    COLOR(bg_canvas);
    COLOR(bg_surface);
    COLOR(bg_elevated);
    COLOR(bg_hover);
    COLOR(bg_active);
    COLOR(border_subtle);
    COLOR(border_focus);
    COLOR(text_primary);
    COLOR(text_secondary);
    COLOR(text_muted);
    COLOR(accent_primary);
    COLOR(accent_primary_fg);
    COLOR(accent_success);
    COLOR(accent_warning);
    COLOR(accent_danger);
    SIZE(radius_sm);
    SIZE(radius_md);
    SIZE(radius_lg);
    SIZE(font_size_sm);
    SIZE(font_size_md);
    SIZE(font_size_lg);
}

int main(void) {
    gpui_theme_t light = gpui_kit_theme_light();
    gpui_theme_t dark = gpui_kit_theme_dark();
    if (light.mode != GPUI_THEME_LIGHT || dark.mode != GPUI_THEME_DARK) {
        fputs("Unexpected native theme mode\n", stderr);
        return 1;
    }
    dump(light);
    dump(dark);
}
"""


def native_values():
    with tempfile.TemporaryDirectory() as directory:
        source = Path(directory) / "probe.c"
        binary = source.with_suffix(".exe")
        source.write_text(PROBE)
        compiler = shlex.split(os.environ.get("CC", "cc"))
        subprocess.run([*compiler, "-std=c2x", "-Iinclude", source,
                        "src/kit/theme.c", "-o", binary], cwd=ROOT, check=True)
        return subprocess.check_output([binary], text=True).splitlines()


def declarations(css, selector):
    blocks = re.findall(r"^\s*" + re.escape(selector) + r"\s*\{([^{}]*)\}", css, re.M)
    if not blocks:
        raise SystemExit(f"Missing {selector} block")
    values = {}
    for declaration in ";".join(blocks).split(";"):
        name, _, value = declaration.partition(":")
        name = name.strip()
        if name.startswith("--gk-"):
            if name in values:
                raise SystemExit(f"Duplicate {selector} {name}")
            values[name] = value.strip().lower()
    return values


def main():
    css = re.sub(r"/\*.*?\*/", "", (ROOT / "ui-kit/kit.css").read_text(), flags=re.S)
    themes = {mode: declarations(css, selector) for mode, selector in SELECTORS.items()}
    errors = []
    lines = native_values()
    if len(lines) != 42:
        raise SystemExit("Expected 21 native fields per theme")
    lines = iter(lines)
    for mode, values in themes.items():
        fields = dict(next(lines).split(maxsplit=1) for _ in range(21))
        if len(fields) != 21:
            raise SystemExit(f"Expected 21 distinct native fields for {mode}")
        for field, expected in fields.items():
            name = "--gk-" + field.replace("_", "-")
            actual = values.get(name, "<missing>")
            if actual != expected:
                errors.append(f"{mode} {name} expected {expected}, found {actual}")
    if errors:
        raise SystemExit("\n".join(errors))
    print("Native and CSS themes agree for light and dark modes.")


if __name__ == "__main__":
    main()
