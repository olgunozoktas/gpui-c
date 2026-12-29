"""Compare rendered gallery controls with the kit's computed theme tokens."""
from playwright.sync_api import expect


def _luminance(rgb):
    def linear(channel):
        c = channel / 255
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4

    return sum(weight * linear(channel)
               for weight, channel in zip((0.2126, 0.7152, 0.0722), rgb))


def _check_mode(gallery, mode):
    tokens = gallery.evaluate("""el => {
        const style = getComputedStyle(el);
        const result = {};
        for (const key of ['accent-primary', 'accent-primary-fg', 'accent-danger',
                           'radius-md', 'font-size-md', 'bg-surface', 'text-primary', 'border-focus']) {
            result[key] = style.getPropertyValue('--gk-' + key).trim();
        }
        return result;
    }""")
    assert all(tokens.values()), (mode, tokens)

    def rgb(name):
        # Native opaque sRGB tokens are emitted as six-digit hex colors.
        value = tokens[name]
        assert value.startswith("#") and len(value) == 7, (mode, name, value)
        return tuple(bytes.fromhex(value[1:]))

    for kind in ("primary", "danger"):
        button = gallery.locator(f'#buttons button[data-gpui-action="{kind}"]')
        expect(button).to_be_visible()
        expect(button).to_have_css("background-color", f"rgb{rgb('accent-' + kind)}")
        expect(button).to_have_css("color", f"rgb{rgb('accent-primary-fg')}")
        expect(button).to_have_css("border-radius", tokens["radius-md"])
        expect(button).to_have_css("font-size", tokens["font-size-md"])
        button.evaluate("el => el.setAttribute('aria-pressed', 'true')")
        try:
            expect(button).to_have_css("color", f"rgb{rgb('accent-primary-fg')}")
            expect(button).to_have_css("background-color", f"rgb{rgb('accent-' + kind)}")
        finally:
            button.evaluate("el => el.removeAttribute('aria-pressed')")
    panel = gallery.locator("#account .gk-panel")
    expect(panel).to_be_visible()
    expect(panel).to_have_css("background-color", f"rgb{rgb('bg-surface')}")
    expect(panel).to_have_css("color", f"rgb{rgb('text-primary')}")
    email = panel.locator("input[type=email]")
    email.focus()
    expect(email).to_have_css("color", f"rgb{rgb('text-primary')}")
    entry = panel.locator('[data-gpui-part=entry]:has(input[type=email])')
    expect(entry).to_have_css("background-color", f"rgb{rgb('bg-surface')}")
    expect(entry).to_have_css("outline-color", f"rgb{rgb('border-focus')}")
    expect(entry).to_have_css("outline-style", "solid")
    for kind in ("primary", "danger"):
        low, high = sorted(_luminance(rgb(key)) for key in ("accent-" + kind, "accent-primary-fg"))
        contrast = (high + 0.05) / (low + 0.05)
        assert contrast >= 4.5, (mode, kind, contrast)
    return tokens["bg-surface"]


def check_theme_web(page):
    gallery = page.locator("#kit-gallery")
    toggle = page.locator("#theme-toggle")
    dark = gallery.get_attribute("data-mode") == "dark"
    initial, other = ("dark", "light") if dark else ("light", "dark")
    surface = _check_mode(gallery, initial)
    toggle.click()
    try:
        assert (gallery.get_attribute("data-mode") == "dark") != dark
        other_surface = _check_mode(gallery, other)
        assert other_surface != surface, "Theme switch left panel surface unchanged"
    finally:
        toggle.click()
        assert (gallery.get_attribute("data-mode") == "dark") == dark
