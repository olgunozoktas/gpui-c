"""Failure cases for the literal-only theme exporter."""
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch

import theme_tokens as theme


class ThemeTest(unittest.TestCase):
    def test_invalid(self):
        source = """gpui_theme_t gpui_kit_theme_light(void) {
    gpui_theme_t t = {
        .mode = GPUI_THEME_LIGHT,
        .bg_surface = rgb(0xFFFFFFU),
        .accent_primary = rgb(0x574CC9U),
        .radius_sm = 4.00f,
    };
    return t;
}"""
        schema = {"bg_surface":"uint32_t", "accent_primary":"uint32_t", "radius_sm":"float"}
        self.assertEqual(theme.tokens(source, schema, "light")["radius_sm"], "4px")
        for changed in (source.replace(".mode = GPUI_THEME_LIGHT,", ""),
                        source.replace("return t;", "t.radius_sm = 9.0f; return t;")):
            with self.assertRaises(ValueError):
                theme.tokens(changed, schema, "light")
        for line in ("", ".accent_primary = rgb(0xFFFFFFU),", ".bg_surface = rgb(42U),",
                     ".bg_surface = 1.0f,", ".bg_surface = rgb(0xFFFFFFU); color:red,"):
            changed = source.replace(".bg_surface = rgb(0xFFFFFFU),", line)
            with self.subTest(line=line), self.assertRaises(ValueError):
                theme.tokens(changed, schema, "light")

    def test_stale(self):
        with TemporaryDirectory() as tmp:
            css = Path(tmp) / "kit.css"
            original = theme.CSS.read_text()
            css.write_text(original.replace("--gk-bg-canvas:", "--stale:", 1))
            with patch.object(theme, "CSS", css):
                with self.assertRaises(ValueError):
                    theme.check()
                theme.check(write=True)
                self.assertEqual(css.read_text(), original)
                theme.check()


if __name__ == "__main__":
    unittest.main()
