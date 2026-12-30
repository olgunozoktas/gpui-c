"""Scene ids and command ids match wasm/gpui_wasm_exports.c."""
from html import escape

SCENES = (
    ("gallery", "Gallery", "Explore the controls and switch between panels inside the canvas.",
     "M3 3h7v7H3zM14 3h7v7h-7zM3 14h7v7H3zM14 14h7v7h-7z"),
    ("dashboard", "Dashboard", "Animate the bars or reverse the sidebar while it moves.",
     "M4 20v-6h3v6zM11 20V4h3v16zM18 20V9h3v11z"),
    ("editor", "Code editor", "Insert a C comment or delete a character from the sample buffer.",
     "M7 6l-6 6 6 6M17 6l6 6-6 6M14 3l-4 18"),
    ("table", "Virtual table", "Swipe, use the arrow keys or jump to a row from 0 to 99,999.",
     "M3 4h18v16H3zM3 9h18M3 14h18M9 9v11"),
    ("dock", "Dock layout", "Inspect how the split layout divides space between panes.",
     "M3 4h18v16H3zM10 4v16M10 12h11"),
    ("diagnostics", "Diagnostics", "Compare draw calls, tiles and framebuffer hashes across WASM variants.",
     "M2 12h5l3-9 4 18 3-9h5"),
)
ACTIONS = ((1, 2, "Toggle sidebar"), (1, 3, "Reverse sidebar"), (1, 4, "Animate bars"),
           (1, 5, "Toggle dialog"), (1, 6, "Scroll rows"), (2, 13, "Insert comment"),
           (2, 12, "Backspace"))


def showcase_header():
    tabs = []
    for index, (slug, name, hint, path) in enumerate(SCENES):
        tabs.append(f'''<button type="button" role="tab" class="scene-tab" id="scene-{slug}"
 data-gpui-id="scene-{slug}" data-slug="{slug}" data-scene-tab="{index}" data-hint="{escape(hint)}"
 aria-selected="{str(index == 0).lower()}" aria-controls="scene-panel" tabindex="{0 if not index else -1}">
<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7"
 stroke-linejoin="round" stroke-linecap="round" aria-hidden="true"><path d="{path}"/></svg>{name}</button>''')
    commands = "".join(
        f'<button type="button" class="btn-ghost" hidden disabled data-gpui-id="scene-action-{action}" '
        f'data-scene="{scene}" data-scene-action="{action}">{label}</button>'
        for scene, action, label in ACTIONS)
    return f'''<link rel="stylesheet" href="./scenes.css">
<script type="module" src="./scenes.js"></script>
<h1>Web examples</h1>
<p class="lead">Explore six scenes rendered in C with WebAssembly. Use the left and right arrows to
switch tabs. Copy the page address to share the selected scene.</p>
<div id="scene-tabs" class="scene-tabs" role="tablist" aria-label="Web examples">{"".join(tabs)}</div>
<section class="demo-card" id="scene-panel" role="tabpanel" aria-labelledby="scene-gallery" aria-busy="true">
  <div class="demo-toolbar">
    <p id="scene-hint">{SCENES[0][2]}</p>
    <span id="demo-status" class="demo-status" role="status">Loading WebAssembly…</span>
    <div class="ctrl-actions" id="scene-actions">{commands}</div>
    <div id="table-nav" hidden>
      <span id="table-visible" data-gpui-id="table-visible"></span>
      <form id="table-seek">
        <label for="table-row">Row</label>
        <input id="table-row" type="number" inputmode="numeric" required min="0" max="99999" step="1"
          value="0" disabled data-gpui-id="table-row">
        <button class="btn-primary" type="submit" disabled data-gpui-id="table-jump">Go</button>
      </form>
    </div>
  </div>'''
