"""Use the guide's reviewed captures and explicitly label portable references."""
from html import escape

from platform_guides import PLATFORMS, icon, themed_image


def field_views(captures):
    tabs, panels = [], []
    for host, title, note, frames in (
        ("linux", "X11 on Xvfb",
         "Follow the focus ring with Tab, then press Enter on the empty form. "
         "The six light and dark frames also matched Wayland on headless Sway.",
         (("email", "Email focus"), ("password", "Password focus"), ("errors", "Validation errors"))),
        ("windows", "Win32 under Wine",
         "The Win32 example uses GDI on a Linux virtual display. "
         "Check DPI scaling, input methods and Narrator on Windows hardware.",
         (("email", "Email focus"), ("password", "Password focus"), ("errors", "Validation errors"))),
        ("macos", "Linux desktop reference",
         "The interactive AppKit form is gated. This shared C layout shows initial email focus. "
         "A macOS capture and Retina checks are pending.",
         (("desktop", "Portable layout · dark only"),)),
        ("android", "Linux phone-width reference",
         "The portable C renderer shows two errors after an empty submission. "
         "The APK is built. Device capture, keyboard resizing and TalkBack checks are pending.",
         (("portable", "Portable layout · light only"),)),
        ("ios", "UIKit in the iOS 18.5 Simulator",
         "The empty forms were captured at one pixel per logical point, without system bars "
         "or a keyboard. Retina sharpness and physical input still need testing.",
         (("iPhone", "iPhone 16 Pro"), ("iPad", "iPad Pro 11-inch"))),
    ):
        name = escape(PLATFORMS[host]["name"])
        tabs.append(f'<a id="tab-{host}" href="#field-{host}" data-gpui-id="field-tab-{host}">'
                    f'{icon(host)}{name}</a>')
        images = []
        for key, label in frames:
            w, h, light, dark = captures[host][key]
            if light != dark:
                light, dark = (f"../../platforms/{host}/{path}" for path in (light, dark))
            alt = escape(f"{title} · {label} at full size")
            img = themed_image(w, h, dark, alt, f' data-dark="{dark}" data-light="{light}"')
            images.append(f'<figure><a href="{dark}" data-gpui-id="field-{host}-{key.lower()}">'
                          f'{img}<span>Open full image</span></a><figcaption>{label}<small>{w} × {h}</small></figcaption></figure>')
        fragment = "#account" if host in ("linux", "windows", "ios") else ""
        panels.append(f'''<section class="field-panel" id="field-{host}" data-gpui-id="field-panel-{host}">
<div class="field-caption"><h2>{title}</h2>
<a href="../../platforms/{host}/{fragment}" data-gpui-id="field-guide-{host}">{name} guide →</a></div>
<p>{note}</p>
<div class="field-frames frames-{len(images)}">{"".join(images)}</div></section>''')
    return f'''<nav class="field-index" aria-label="On this page">
<a href="#field-views" data-gpui-id="field-jump-views">Platform views</a>
<a href="#short-windows" data-gpui-id="field-jump-layout">Layout</a>
<a href="#portable-edits" data-gpui-id="field-jump-text">Typing</a>
<a href="#field-code" data-gpui-id="field-jump-code">C23 example</a>
<a href="#field-api" data-gpui-id="field-jump-api">API</a></nav>
<div id="field-views" data-gpui-scope="field-views" data-gpui-component="tabs">
<nav class="field-tabs" aria-label="Text field platforms">{"".join(tabs)}</nav>
{"".join(panels)}</div>'''
