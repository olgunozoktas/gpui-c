#!/usr/bin/env python3
"""
Node-free Catalog-Driven GitHub Pages Static Site Generator for GPUI-C.
Generates ordinary static HTML, CSS, local ES module JS, search index, sitemap.xml,
404.html, .nojekyll, and verified WASM package under _site/ with configurable --base-path
(default /gpui-c/). Zero Node.js, zero inline <script>, zero remote CDNs, zero innerHTML.
"""
import argparse
import platform_guides as platforms
from field_views import field_views
import performance_page
import performance_charts
import wide_redraw_report
import lifecycle_report
import scene_mount_report
from native_reference import native_results
from accordion_report import accordion_report, merged_report
from combobox_report import mount_report
from gsap_report import gsap_report
from arena_report import arena_report
from interner_report import interner_report
from tile_report import tile_report
from dashboard_report import dashboard_report, uniform_report, release_report, idle_report
from wasm_mount_report import wasm_mount_report
from gsap_cache_report import cache_report
from directory_report import directory_report, directory_pair_report
import html
import json
import os
import shutil
from pathlib import Path
from statistics import median
import subprocess
import sys

CSP_META = (
    "default-src 'self'; "
    "script-src 'self' 'wasm-unsafe-eval'; "
    "style-src 'self'; "
    "img-src 'self' data:; "
    "media-src blob:; "
    "connect-src 'self'; "
    "font-src 'self'; "
    "object-src 'none'; "
    "base-uri 'self'"
)


def git_rev(root: str) -> str:
    try:
        return subprocess.check_output(["git", "-C", root, "rev-parse", "--short=12", "HEAD"], text=True).strip()
    except Exception:
        return "local"


def norm_base(bp: str) -> str:
    s = "/" + bp.strip("/")
    return "/" if s == "/" else s + "/"


def rel_prefix(route: str) -> str:
    """Compute relative path from nested directory route back to site root."""
    depth = len([p for p in route.strip("/").split("/") if p])
    return "./" if depth == 0 else "../" * depth


def write_file(path: str, content: str):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(content)


GUIDES = [
    ("index.html", "Get started", "install build cmake quickstart linux dashboard native example"),
    ("api/", "C API & web ABI", "gpui_app_create gpui_window_create gpui_window_set_render_cb gpui_window_step_frame gpui_web security"),
    ("showcase/", "Web examples", "wasm canvas scenes loadGpuiWasmModule"),
    ("index.html#platforms", "Platform support", "component matrix scalar simd128 windows macos android ios"),
    ("performance/", "Performance", "benchmarks rendering latency"),
]


def build_sidebar(catalog: list, active_route: str, rp: str) -> str:
    out = ['<nav class="nav-group" aria-label="Primary"><div class="nav-title">Guide</div>']
    for key, (route, label, _) in zip(("start","api","web","matrix","perf"), GUIDES, strict=True):
        out.append(platforms.nav(key, label, route, rp, active_route or "index.html"))
    out.append(f'<a class="nav-link kit-link" data-gpui-id="nav-ui-kit" href="{rp}ui/">UI Kit docs <svg aria-hidden="true" width="14" height="14" viewBox="0 0 14 14" fill="none" stroke="currentColor"><path d="M3 11 11 3M4 3h7v7"/></svg></a></nav>')

    out.append('<nav class="nav-group" aria-label="Native platforms"><div class="nav-title">Native platforms</div>')
    for slug, data in platforms.PLATFORMS.items():
        out.append(platforms.nav(slug, data["name"], f"platforms/{slug}/", rp, active_route))
    out.append(platforms.nav("design", "Design comparison", "platforms/design/", rp, active_route))
    out.append("</nav>")
    # Keep reference navigation independent from public catalog categories.
    groups = {
        "controls": ("UI controls", "controls"),
        "workspace": ("Data & workspace", "workspace"),
        "engine": ("Engine & rendering", "matrix"),
        "native": ("Native APIs", "linux"),
    }
    categories = {
        "Components": "controls", "Data & Workspace": "workspace",
        "Fundamentals & Rendering": "engine", "Animation": "engine",
        "Native-Only Facilities": "native",
    }
    out.append('<nav class="references" aria-label="Reference"><div class="nav-title">Reference</div>')
    for key, (label, icon) in groups.items():
        items = [item for item in catalog if categories[item["category"]] == key]
        if not items:
            continue
        opened = " open" if any(c["route"] == active_route for c in items) else ""
        out.append(f'<details class="ref-group"{opened}>'
                   f'<summary data-gpui-id="nav-group-{key}">{platforms.icon(icon)}{label}</summary>')
        for c in items:
            cls = "nav-link active" if c["route"] == active_route else "nav-link"
            current = ' aria-current="page"' if c["route"] == active_route else ""
            out.append(f'<a class="{cls}" data-gpui-id="nav-page-{c["id"]}" '
                       f'href="{rp}{c["route"]}"{current}>{html.escape(c["name"])}</a>')
        out.append("</details>")
    out.append("</nav>")
    return "\n".join(out)


def page_shell(
    title: str,
    description: str,
    active_route: str,
    base_path: str,
    catalog: list,
    rev: str,
    version: str,
    body_html: str,
    page_config: dict,
) -> str:
    # Pages serves the same document at any missing URL, at arbitrary depth.
    if active_route == "404.html":
        rp = "./"
        location_meta = (f'<base href="{html.escape(base_path)}">'
                         '<meta name="robots" content="noindex">')
    else:
        rp = rel_prefix(active_route)
        canonical = f"https://olgunozoktas.github.io{base_path}{active_route}"
        location_meta = f'<link rel="canonical" href="{html.escape(canonical)}">'
    sidebar = build_sidebar(catalog, active_route, rp)
    cfg_attr = html.escape(json.dumps(page_config, separators=(",", ":")))

    canvas = 'id="gpui-demo-canvas"' in body_html
    preload = (f'<link rel="modulepreload" href="{rp}wasm/gpui-c.js" media="(scripting: enabled)">'
               if canvas and active_route != "performance/" else "")
    variant_button = ('<button type="button" class="btn-ghost" id="variant-toggle" title="Switch Scalar / SIMD128 WASM">SIMD128</button>'
                      if canvas or active_route == "ui-kit/" else "")
    native_css = ('<link rel="stylesheet" href="../catalog.css">'
                  if page_config.get("native_catalog") else "")
    kit_assets = ('<link rel="stylesheet" href="./kit.css"><link rel="stylesheet" href="./layout.css"><link rel="stylesheet" href="./workspace.css"><link rel="stylesheet" href="./overlays.css"><link rel="stylesheet" href="./documents.css"><link rel="stylesheet" href="./choices.css"><link rel="stylesheet" href="./scales.css"><link rel="stylesheet" href="./steps.css"><link rel="stylesheet" href="./period.css"><link rel="stylesheet" href="./combobox.css"><link rel="stylesheet" href="./directory.css"><link rel="stylesheet" href="./shell.css"><link rel="stylesheet" href="./app-shell.css"><link rel="stylesheet" href="./projects.css"><link rel="stylesheet" href="./tasks.css"><link rel="stylesheet" href="./inbox.css"><link rel="stylesheet" href="./invitations.css"><link rel="stylesheet" href="./settings.css"><link rel="stylesheet" href="./account.css"><script type="module" src="./demo.js"></script>'
                  if active_route == "ui-kit/" else "")
    return f"""<!DOCTYPE html>
<html lang="en" data-theme="dark">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <meta http-equiv="Content-Security-Policy" content="{CSP_META}">
  <title>{html.escape(title)} — GPUI-C Documentation</title>
  <meta name="description" content="{html.escape(description)}">
  <link rel="icon" href="data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 32 32'%3E%3Crect width='32' height='32' rx='6' fill='%233b82f6'/%3E%3Ctext x='16' y='22' font-size='16' font-family='sans-serif' font-weight='bold' text-anchor='middle' fill='white'%3EG%3C/text%3E%3C/svg%3E">
  {location_meta}
  <script src="{rp}assets/theme.js"></script>
  <link rel="stylesheet" href="{rp}assets/styles.css">
  {preload}
  {native_css}{kit_assets}
  {'<link rel="stylesheet" href="views.css">' if active_route == "components/field/" else ''}
</head>
<body data-root="{rp}" data-base-path="{html.escape(base_path)}" data-page-config="{cfg_attr}">
  <header class="topbar">
    <div class="topbar-left">
      <button type="button" class="btn-icon" id="menu-toggle" data-gpui-id="docs-menu" aria-label="Toggle navigation" aria-controls="sidebar" aria-expanded="false">
        <svg aria-hidden="true" width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><path d="M3 6h18M3 12h18M3 18h18"/><path d="M5 5l14 14M19 5L5 19"/></svg>
      </button>
      <a class="brand" href="{rp}index.html">GPUI-C <span class="brand-ver">v{html.escape(version)}</span> <span class="release-stage" title="APIs and layouts may change">Alpha</span></a>
    </div>
    <div class="topbar-right">
      <div class="search-wrap" role="search">
        <label class="sr-only" for="site-search">Search documentation</label>
        <input id="site-search" type="search" maxlength="160" data-gpui-id="docs-search" data-gpui-component="search" data-gpui-part="control" data-gpui-action="set" data-gpui-actions='["set"]' aria-controls="search-results" placeholder="Search docs" autocomplete="off">
        <span id="search-status" role="status" class="sr-only"></span>
        <div id="search-results" class="search-results" hidden></div>
      </div>
      {variant_button}
      <button type="button" class="btn-ghost" id="theme-toggle" data-gpui-id="docs-theme" data-gpui-action="activate" data-gpui-actions="[&quot;activate&quot;]" data-gpui-state="{{&quot;disabled&quot;:false}}" title="Toggle Light / Dark theme">Light</button>
    </div>
  </header>

  <div class="layout-shell">
    <button type="button" id="menu-dismiss" hidden tabindex="-1" aria-controls="sidebar" aria-label="Close navigation"
            data-gpui-id="docs-menu-dismiss" data-gpui-action="dismiss"></button>
    <aside class="sidebar" id="sidebar">
      {sidebar}
    </aside>
    <main class="main-content" id="main-content" tabindex="-1">
      {body_html}
      <footer class="site-footer">
        GPUI-C v{html.escape(version)} · {html.escape(rev)} · Apache-2.0
      </footer>
    </main>
  </div>

  {'<script src="../previews.js"></script>' if native_css else ''}
  {'<script src="views.js"></script>' if active_route == "components/field/" else ''}
  <script type="module" src="{rp}assets/docs-app.js"{' async' if native_css else ''}></script>
</body>
</html>
"""


def build_styles_css() -> str:
    return """/* GPUI-C Documentation Studio Theme — Clean Editorial Dark/Light, Zero External Fonts */
:root {
  --bg: #0c0e13;
  --surface: #141821;
  --elevated: #1c2230;
  --border: #283142;
  --text: #eef2f8;
  --text-muted: #98a4ba;
  --accent: #3b82f6;
  --accent-hover: #2563eb;
  --success: #10b981;
  --warning: #f59e0b;
  --danger: #ef4444;
  --code-bg: #0f131a;
  --radius: 8px;
  --sidebar-w: 252px;
  --topbar-h: 56px;
  --font-sans: system-ui, -apple-system, "Segoe UI", Roboto, Ubuntu, Cantarell, sans-serif;
  --font-mono: ui-monospace, "SFMono-Regular", Menlo, Consolas, "Liberation Mono", monospace;
}

html[data-theme="light"] {
  --bg: #f6f8fb;
  --surface: #ffffff;
  --elevated: #eef2f7;
  --border: #d5dde9;
  --text: #111827;
  --text-muted: #4b5563;
  --accent: #2563eb;
  --accent-hover: #1d4ed8;
  --code-bg: #f1f5f9;
}

*, *::before, *::after { box-sizing: border-box; }
html { scroll-behavior: smooth; -webkit-font-smoothing: antialiased; -moz-osx-font-smoothing: grayscale; }
html, body { margin: 0; padding: 0; background: var(--bg); color: var(--text); font-family: var(--font-sans); line-height: 1.6; overflow-x: clip; }

.sr-only { position: absolute; width: 1px; height: 1px; overflow: hidden; clip: rect(0,0,0,0); border: 0; }

.topbar {
  position: sticky; top: 0; z-index: 30;
  height: var(--topbar-h); padding: 0 20px;
  display: flex; align-items: center; justify-content: space-between; gap: 12px;
  background: rgba(15, 23, 42, 0.85); backdrop-filter: blur(12px);
  border-bottom: 1px solid var(--border);
}
html[data-theme="light"] .topbar { background: rgba(255, 255, 255, 0.88); }
.topbar-left, .topbar-right { display: flex; align-items: center; gap: 10px; }
.brand { color: var(--text); font-weight: 700; font-size: 1.05rem; text-decoration: none; letter-spacing: -0.025em; }
.release-stage { display:inline-block; vertical-align:middle; margin-left:3px; font:650 11px/1.5 var(--font-sans,system-ui); letter-spacing:.02em; padding:1px 7px; color:var(--accent); border:1px solid color-mix(in srgb,var(--accent) 40%,transparent); background:color-mix(in srgb,var(--accent) 9%,transparent); border-radius:6px; }
.brand-ver { font-size: 0.78rem; color: var(--accent); font-weight: 600; }

.search-wrap { position: relative; }
#site-search {
  width: 240px; max-width: 40vw; padding: 6px 12px; border-radius: 8px;
  border: 1px solid var(--border); background: var(--bg); color: var(--text); font-size: 0.85rem;
}
.search-results {
  position: absolute; top: calc(100% + 6px); right: 0; width: 340px; max-height: min(360px, 100dvh - 110px); overflow-y: auto; overscroll-behavior: contain; overflow-wrap:anywhere;
  background: var(--surface); border: 1px solid var(--border); border-radius: 10px;
  box-shadow: 0 16px 36px rgba(0,0,0,0.4); z-index: 40; padding: 6px;
}
.search-item { display: block; padding: 8px 10px; border-radius: 6px; text-decoration: none; color: var(--text); font-size: 0.86rem; }
.search-item:hover, .search-item:focus { background: var(--elevated); outline: none; }
.search-item:focus-visible { outline:2px solid var(--accent); outline-offset:-2px; }
.search-item small { display: block; color: var(--text-muted); font-size: 0.75rem; }

.btn-primary, .btn-ghost, .btn-icon {
  font-family: inherit; font-size: 0.82rem; font-weight: 600; cursor: pointer;
  border-radius: 8px; padding: 6px 13px; border: 1px solid var(--border);
  text-decoration: none; display: inline-flex; align-items: center; gap: 6px;
  transition: background 140ms ease, border-color 140ms ease, transform 100ms ease;
}
.btn-primary { background: var(--accent); color: #fff; border-color: var(--accent); box-shadow: 0 1px 2px rgba(0,0,0,0.2); }
.btn-primary:hover { background: var(--accent-hover); }
.btn-ghost, .btn-icon { background: var(--elevated); color: var(--text); }
.btn-ghost:hover, .btn-icon:hover { border-color: var(--accent); }
.btn-icon { display: none; }

.layout-shell { display: flex; min-height: calc(100vh - var(--topbar-h)); width: 100%; }
.sidebar {
  width: var(--sidebar-w); flex: 0 0 var(--sidebar-w);
  position: sticky; top: var(--topbar-h); height: calc(100vh - var(--topbar-h));
  background: var(--surface); border-right: 1px solid var(--border);
  padding: 18px 12px; overflow-y: auto;
}
.kit-link { margin-top:8px; border-top:1px solid var(--border); }
.guide { max-width: 52rem; margin: 0 auto; }
.guide h1 { font-size:clamp(2rem, 5vw, 3rem); line-height:1.2; }
.kit-benchmarks h2, .guide h2, h2[id], #native-api, #web-abi, #targets { scroll-margin-top: 8rem; }
.guide p, .guide summary { overflow-wrap:anywhere; }
.guide summary { cursor:pointer; font-weight:600; }
.guide pre { margin-top:0; padding:1rem; }
.guide pre code { font-size:inherit; line-height:1.65; }
.guide .code-head { font-size:.85rem; color:var(--text-muted); }
.main-content a:not([class]) { color:var(--accent); text-underline-offset:.18em; }
.nav-group { margin-bottom: 20px; }
.nav-title { font-size: 0.7rem; font-weight: 700; text-transform: uppercase; letter-spacing: 0.08em; color: var(--text-muted); padding: 4px 10px; }
.nav-link {
  display: flex; align-items: center; justify-content: space-between;
  padding: 7px 10px; border-radius: 7px; text-decoration: none; color: var(--text-muted); font-size: 0.87rem;
  transition: background 120ms ease, color 120ms ease;
}
.nav-link:hover { background: var(--elevated); color: var(--text); }
.nav-link.active { background: rgba(59, 130, 246, 0.14); color: var(--accent); font-weight: 600; }
.account-shots { display:grid; grid-template-columns: 1fr 2.8fr; gap:1rem; align-items:center; }
.account-shots.short-windows { grid-template-columns:390fr 620fr; }
.account-shots img { width:100%; height:auto; border-radius:12px; border:1px solid var(--border); }
@media (max-width:640px) { .account-shots, .account-shots.short-windows { grid-template-columns: 1fr; } }

.main-content { flex: 1 1 auto; min-width: 0; max-width: 1120px; margin: 0 auto; padding: 32px 40px 64px; }

h1 { margin: 0 0 10px; font-size: 2rem; font-weight: 750; letter-spacing: -0.03em; }
h2 { margin: 32px 0 14px; font-size: 1.28rem; font-weight: 700; letter-spacing: -0.02em; border-bottom: 1px solid var(--border); padding-bottom: 8px; }
h3 { margin: 20px 0 8px; font-size: 1.04rem; font-weight: 650; }
p.lead { color: var(--text-muted); font-size: 1.02rem; margin: 0 0 22px; max-width: 78ch; }

.badge-row { display: flex; flex-wrap: wrap; gap: 8px; margin-bottom: 20px; }
.pill { font-size: 0.75rem; font-weight: 600; padding: 4px 11px; border-radius: 999px; background: var(--elevated); border: 1px solid var(--border); }
.pill.ok { border-color: rgba(34, 197, 94, 0.45); background: rgba(34, 197, 94, 0.1); color: var(--success); }
.pill.warn { border-color: rgba(245, 158, 11, 0.45); background: rgba(245, 158, 11, 0.1); color: var(--warning); }
.pill.info { border-color: rgba(59, 130, 246, 0.45); background: rgba(59, 130, 246, 0.1); color: var(--accent); }

.demo-card {
  background: var(--surface); border: 1px solid var(--border); border-radius: 12px;
  padding: 18px; margin-bottom: 26px; box-shadow: 0 8px 28px rgba(0, 0, 0, 0.22);
}
.demo-toolbar { display: flex; flex-wrap: wrap; align-items: center; justify-content: space-between; gap: 10px; margin-bottom: 14px; }
.demo-status { font-family: var(--font-mono); font-size: 0.78rem; color: var(--text-muted); }
.demo-grid { display: grid; grid-template-columns: minmax(0, 1fr) 268px; gap: 16px; align-items: start; }
.demo-grid.full { grid-template-columns: minmax(0, 1fr); }
.canvas-frame {
  position: relative; background: #090c14; border: 1px solid var(--border); border-radius: 10px;
  overflow: auto; padding: 10px; display: flex; justify-content: center;
}
canvas.gpui-canvas {
  display: block; width: auto; max-width: 100%; height: auto; cursor: pointer;
  touch-action: pan-y; border-radius: 6px; image-rendering: auto;
}
.canvas-error { padding: 14px; color: var(--danger); font-family: var(--font-mono); font-size: 0.84rem; }

.controls-panel {
  background: var(--elevated); border: 1px solid var(--border); border-radius: 6px; padding: 12px;
  display: flex; flex-direction: column; gap: 10px;
}
.ctrl-row { display: flex; flex-direction: column; gap: 4px; font-size: 0.84rem; }
.ctrl-row label { display: flex; justify-content: space-between; color: var(--text-muted); font-weight: 500; }
.ctrl-row input[type="range"], .ctrl-row select { width: 100%; }
.ctrl-row.check { flex-direction: row; align-items: center; justify-content: space-between; }
.ctrl-actions { display: flex; flex-wrap: wrap; gap: 6px; margin-top: 4px; }

.telemetry-bar {
  display: flex; flex-wrap: wrap; gap: 12px; margin-top: 10px; padding: 8px 10px;
  background: var(--code-bg); border: 1px solid var(--border); border-radius: 6px;
  font-family: var(--font-mono); font-size: 0.76rem; color: var(--text-muted);
}

.a11y-mirror {
  margin-top: 10px; padding: 10px; background: var(--code-bg); border: 1px dashed var(--border);
  border-radius: 6px; font-size: 0.8rem;
}
.a11y-mirror-nodes { display: flex; flex-wrap: wrap; gap: 6px; margin-top: 6px; }
.a11y-mirror-nodes > button { background: var(--elevated); color: var(--text); border: 1px solid var(--border); padding: 7px 12px; border-radius: 8px; cursor:pointer; }
.a11y-mirror-nodes > button:is([aria-selected=true],[aria-checked=true],[aria-expanded=true]) { color:var(--accent);border-color:currentColor; }
.a11y-mirror-nodes > div {
  padding: 2px 8px; border-radius: 4px; background: var(--elevated); border: 1px solid var(--border);
  font-family: var(--font-mono); font-size: 0.74rem;
}

pre {
  background: var(--code-bg); border: 1px solid var(--border); border-radius: 6px;
  padding: 14px; overflow-x: auto; font-family: var(--font-mono); font-size: 0.84rem; line-height: 1.45;
}
code { font-family: var(--font-mono); font-size: 0.88em; }

.code-head { display: flex; justify-content: space-between; align-items: center; margin-bottom: 6px; }

table.data-tbl { width: 100%; border-collapse: collapse; margin: 14px 0; font-size: 0.88rem; }
table.data-tbl th, table.data-tbl td { padding: 8px 10px; border: 1px solid var(--border); text-align: left; }
table.native-times td:not(:first-child) { text-align: right; font-variant-numeric: tabular-nums; white-space: nowrap; }
table.native-times td:nth-child(4) { color: var(--accent-hover); font-weight: 600; }
table.data-tbl th { background: var(--elevated); font-weight: 600; }

.callout { padding: 12px 14px; border-radius: 6px; border-left: 3px solid var(--accent); background: var(--surface); border-top: 1px solid var(--border); border-right: 1px solid var(--border); border-bottom: 1px solid var(--border); margin: 14px 0; }
.callout.warn { border-left-color: var(--warning); }



.pager { display: flex; justify-content: space-between; margin-top: 32px; padding-top: 16px; border-top: 1px solid var(--border); }
.pager a { color: var(--accent); text-decoration: none; font-weight: 600; font-size: 0.9rem; }
.site-footer { margin-top: 40px; padding-top: 16px; border-top: 1px solid var(--border); color: var(--text-muted); font-size: 0.8rem; display: flex; flex-direction: column; gap: 4px; }

@media (max-width: 900px) {
  :root { --topbar-h:var(--compact-header, 101px); }
  .topbar { flex-wrap: wrap; height: auto; padding: 4px 12px; gap: 4px; }
  .topbar button, #site-search { min-height:44px; }
  .topbar button { padding-inline:10px; justify-content:center; }
  #menu-toggle { width:44px; }
  #menu-toggle[aria-expanded=true] { background:var(--elevated); color:var(--accent); border-color:var(--accent); }
  #menu-toggle[aria-expanded=true] path:first-child, #menu-toggle[aria-expanded=false] path:last-child { display:none; }
  .brand { display:flex; align-items:center; gap:6px; flex-wrap:wrap; }
  .topbar .topbar-left { justify-content:flex-start; gap:10px; }
  .release-stage { margin-left:0; }
  .search-results { max-height:min(360px, 100dvh - var(--topbar-h) - 12px); }
  .topbar-left, .topbar-right { width: 100%; justify-content: space-between; flex-wrap: wrap; gap: 6px; }
  .search-wrap { flex:1 1 7rem; min-width:0; }
  #site-search { width:100%; max-width:none; font-size:1rem; }
  .guide pre { white-space:pre-wrap; overflow-wrap:anywhere; }
  .btn-icon { display: inline-flex; }
  .sidebar { position:fixed; inset:var(--topbar-h) auto 0 0; z-index:25; visibility:hidden;
    width:min(320px, 100vw - 48px); height:auto; overscroll-behavior:contain; scroll-padding:12px; }
  #menu-dismiss:not([hidden]) { position:fixed; inset:var(--topbar-h) 0 0; z-index:24;
    background:#07091a80; border:0; touch-action:none; cursor:pointer; }
  :root:has(.sidebar.open) { overflow:hidden; }
  .sidebar .nav-link, .sidebar summary { min-height:44px; }
  .sidebar.open { visibility:visible; }
  .main-content { padding: 16px 12px; width: 100%; }
  .demo-grid { grid-template-columns: minmax(0, 1fr); }
  table.data-tbl { display: block; overflow-x: auto; max-width: 100%; }
}

/* Component studio */
:root { --bg:#101114; --surface:#191a1f; --elevated:#23252c; --border:#33353e; --text:#f4f4f6; --text-muted:#acafbf; --accent:#b5adff; --code-bg:#141519; --action:#6259d9; color-scheme:dark; }
html[data-theme="light"] { --bg:#f5f6f8; --surface:#fff; --elevated:#eff0f4; --border:#d6d8e0; --text:#1b1c22; --text-muted:#505362; --accent:#574cc9; --action:#574cc9; --code-bg:#fafafd; --success:#10694f; color-scheme:light; }
.topbar { background:color-mix(in srgb, var(--bg) 92%,transparent); }
.nav-link.active { background:color-mix(in srgb, var(--accent) 12%,transparent); }
.btn-primary { background:var(--action); color:white; }
.recovery { margin:clamp(12px,7vh,80px) auto; padding:clamp(18px,4vw,48px); border:1px solid var(--border); border-radius:18px; background:linear-gradient(130deg,color-mix(in srgb,var(--accent) 9%,var(--surface)),var(--surface) 65%); }
.recovery h1 { margin:18px 0 10px; font-size:clamp(1.8rem,4vw,3rem); letter-spacing:-.035em; }
.recovery .os-links { margin:24px 0 0; }
.recovery .os-links a { min-height:44px; }
.main-content .recovery .os-links a:first-child { background:var(--action); color:white; }
.recovery .os-links a:first-child svg { color:inherit; }
.scroll-table { overflow-x:auto; }
.kit-topics { display:grid; grid-template-columns:repeat(auto-fit,minmax(140px,1fr)); gap:8px; margin:16px 0; }
/* A wrapped toolbar can consume most of a short viewport. */
@media (max-height:480px), (max-width:360px) {
  body:has(#kit-gallery):not(:has(.sidebar.open)) .topbar { position:relative; }
}
.kit-demo { margin:20px 0; }
/* Keep focused gallery controls stationary during keyboard and pointer transitions. */
html:has(#kit-gallery) { scroll-behavior:auto; }
#kit-gallery, #kit-playground { scroll-margin-top:112px; }
#kit-playground pre { max-height:24rem; overflow:auto; }
#kit-status:empty { display:none; }
@media (prefers-reduced-motion:reduce) { html { scroll-behavior:auto; } }
#kit-gallery .kit-pair, #kit-gallery [id^=example-] { scroll-margin-top:112px; }
#kit-gallery .kit-pair { grid-template-columns:repeat(auto-fit,minmax(min(100%,290px),1fr)); }
#kit-gallery #fields { grid-template-columns:repeat(auto-fit,minmax(min(100%,236px),1fr)); }
#fields > .gk-panel { padding:16px; gap:12px; }
#fields [data-gpui-part=label] { font-weight:600; }
#fields [data-gpui-action=reset] { background:transparent; border-color:transparent; color:var(--accent); padding:4px 8px; min-height:36px; }
#fields [data-gpui-action=reset]:hover { background:var(--gk-soft); border-color:var(--gk-line); }
#fields .gk-control:not(button) { min-height:44px; }
#example-otp-input input:not(:placeholder-shown) { letter-spacing:.45em; text-align:center; font-size:1.125rem; direction:ltr; }
#fields input:not([type=color],[type=radio]) { cursor:text; }
#fields [data-gpui-part=option] { min-height:44px; }
#kit-gallery [id^=example-]:target:not(.gk-settings,.gk-invitations,.gk-projects,.gk-tasks) { outline:2px solid var(--accent); outline-offset:3px; }
.kit-jumps { display:flex; flex-wrap:wrap; gap:8px 16px; margin:12px 0 22px; }
.kit-jumps a { color:var(--accent); font-size:14px; }
.studio { border:1px solid var(--border); border-radius:16px; background:var(--surface); overflow:hidden; margin:24px 0; }
.studio-head,.studio-controls,.studio .ctrl-actions { display:flex; align-items:center; flex-wrap:wrap; gap:12px; }
.studio-head { padding:12px 18px; justify-content:space-between; border-bottom:1px solid var(--border); font-size:14px; }
.studio-head strong::before { content:""; display:inline-block; width:7px; height:7px; margin:0 9px 2px 0; background:var(--success); border-radius:50%; }
.studio .ctrl-actions { margin:0; gap:6px; }
.studio .canvas-frame { background:var(--bg); border:none; border-radius:0; padding:0; justify-content:start; }
.studio canvas.gpui-canvas { margin:auto; flex:none; max-width:none; border-radius:0; image-rendering:auto; }
.studio canvas:focus-visible { outline:2px solid var(--accent); outline-offset:-3px; }
.studio-controls { border-top:1px solid var(--border); padding:16px 18px; gap:16px 28px; }
.studio .ctrl-row { min-width:126px; gap:8px; }
.studio .ctrl-row.check { gap:10px; min-width:0; }
.studio .ctrl-row label { color:var(--text); align-items:center; }
.studio select { padding:6px 10px; border:1px solid var(--border); background:var(--bg); border-radius:7px; }
.studio input { accent-color:var(--action); margin:0; cursor:pointer; }
.studio input[type=checkbox] { appearance:none; background:var(--text-muted); width:34px; height:20px; border-radius:12px; padding:3px; }
.studio input[type=checkbox]::after { content:""; display:block; width:14px; height:14px; border-radius:50%; background:white; }
.studio input[type=checkbox]:checked { background:var(--action); }
.studio input[type=checkbox]:checked::after { transform:translateX(14px); }
.studio .inspector { background:var(--code-bg); padding:12px 18px; border-top:1px solid var(--border); font-size:13px; color:var(--text-muted); }
.inspector summary { cursor:pointer; }
.inspector .badge-row { margin:12px 0; }
.studio .telemetry-bar { overflow-wrap:anywhere; }
.studio .canvas-error { position:absolute; inset:0; background:var(--surface); }
.studio .a11y-mirror:empty { display:none; }
.studio :is(.tab-layer,.accordion-layer,.dialog-layer) { position:absolute; inset:0; margin:auto; max-width:760px; pointer-events:none; }
:is(.tab-layer [role=tab],.accordion-layer button,.dialog-layer button) {
  position:absolute; border:0; padding:0; background:transparent; color:transparent;
  border-radius:7px; cursor:pointer; pointer-events:auto; touch-action:pan-y;
}
:is(.tab-layer [role=tab],.accordion-layer button,.dialog-layer button):hover { background:color-mix(in srgb, var(--accent) 9%, transparent); }
:is(.tab-layer [role=tab],.accordion-layer button,.dialog-layer button):focus-visible { outline:2px solid var(--accent); outline-offset:-2px; }
.dialog-layer dialog {
  position:absolute; inset:auto; margin:0; padding:0; border:0; background:transparent;
  color:transparent; max-width:none; max-height:none; pointer-events:auto; overflow:hidden;
}
.dialog-layer dialog::backdrop { background:transparent; }
.dialog-layer :is(h2,p) { position:absolute; width:1px; height:1px; overflow:hidden; clip-path:inset(50%); }
.accordion-layer { contain:layout style size; }
.accordion-layer h3 { position:absolute; margin:0; }
.accordion-layer button:focus-visible { outline-offset:1px; border-radius:9px; }
.accordion-layer button { inset:0; width:100%; height:100%; }
.tab-layer [role=tabpanel],.accordion-layer [role=region] { position:absolute; width:1px; height:1px; overflow:hidden; clip-path:inset(50%); }
.list-navigation { display:flex; flex-wrap:wrap; gap:8px; align-items:center; justify-content:space-between; padding:10px 18px; color:var(--text-muted); font-size:13px; border-top:1px solid var(--border); }
.list-navigation kbd { background:var(--elevated); color:var(--text); padding:2px 5px; border:1px solid var(--border); border-radius:5px; }
.list-navigation [role=list] { color:var(--text); font-variant-numeric:tabular-nums; border-radius:4px; }
.list-navigation [role=list]:focus-visible { outline:2px solid var(--accent); outline-offset:4px; }
.list-navigation [role=list]::before { content:attr(data-range); }
.list-navigation [role=listitem] { position:absolute; width:1px; height:1px; overflow:hidden; clip-path:inset(50%); white-space:nowrap; }
@media(max-width:900px) {
  .studio-head,.studio-controls { padding:12px; gap:10px; }
  .studio .ctrl-row:not(.check) { flex:1 1 140px; }
  .topbar-right { position:relative; }
  .search-wrap { position:static; }
  .search-results { right:auto; left:0; max-width:100%; }
  .code-head { flex-wrap:wrap; overflow-wrap:anywhere; }
}
@media(min-width:560px) and (max-width:900px) {
  .topbar-left { width:auto; gap:10px; }
  .topbar-right { flex:1 1 280px; justify-content:flex-end; }
  .search-wrap { max-width:320px; }
}

/* Open Design RS 0.6.0, f2ba09d. Use the site's theme tokens for both modes. */
.trace-grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(min(100%, 285px), 1fr)); gap: 18px 32px; }
.trace-grid.seek-grid { grid-template-columns: repeat(auto-fit, minmax(min(100%, max(285px, 45%)), 1fr)); }
/* Open Design RS 0.7.0, 6c9c531. Keep both pointer positions on the same row. */
.accordion-grid { grid-template-columns: repeat(auto-fit, minmax(min(100%, max(290px, 45%)), 1fr)); }
.trace-grid .plot-group { margin: 0; padding: 12px 0; border-top: 1px solid var(--border); }
.trace-grid .plot-name { flex-wrap: wrap; gap: 4px; }
.trace-grid small { display: block; margin: 0 0 8px; color: var(--text-muted); }
.trace-grid .plot-row span:last-child { font-variant-numeric: tabular-nums; }
#desktop, #upstream { scroll-margin-top: 100px; }
.wasm-plot {
  margin: 20px 0 28px;
  padding: clamp(16px, 3vw, 28px);
  background: var(--surface);
  border: 1px solid var(--border);
  border-radius: 14px;
  font-variant-numeric: tabular-nums;
}
.wasm-plot figcaption { display: grid; gap: 6px; }
.wasm-plot figcaption span, .plot-key { font: 12px/1.5 var(--font-mono); color: var(--text-muted); }
.wasm-plot figcaption strong { font-size: clamp(18px, 2.2vw, 24px); line-height: 1.25; letter-spacing: -.025em; }
.plot-key { margin: 8px 0 20px; }
.plot-group { margin-bottom: 22px; }
.plot-name { display: flex; justify-content: space-between; align-items: baseline; font-weight: 650; margin-bottom: 6px; }
.plot-name b { font-size: 13px; color: var(--text); }
.plot-row { display: grid; align-items: center; grid-template-columns: 64px minmax(0, 1fr) 82px; gap: 8px; font-size: 13px; line-height: 2; }
.plot-row svg { display: block; background: var(--elevated); border-radius: 3px; fill: var(--text-muted); }
#task-focus + figure .plot-row:nth-child(3) svg,
.plot-row:last-child svg { fill: var(--accent); }
.mount-plot .plot-row { grid-template-columns: 100px minmax(0,1fr) 50px; }
#dashboard-idle + figure .plot-row { grid-template-columns: 110px minmax(0,1fr) 62px; }
.mount-plot .plot-row:nth-child(even) svg { fill: var(--accent); }
.plot-row span:last-child { font: 12px var(--font-mono); text-align: right; }
.wasm-plot details { border-top: 1px solid var(--border); }
.wasm-plot summary { cursor: pointer; font-size: 14px; font-weight: 600; padding: 12px 0; }
.wasm-plot summary:focus-visible { outline: 2px solid var(--accent-hover); outline-offset: 2px; }
.wasm-plot details p { font-size: 14px; line-height: 1.6; margin: 0 0 14px; }
"""


def build_docs_app_js() -> str:
    return """/**
 * GPUI-C Documentation Interactive Controller (Strict CSP, DOM-safe APIs, Zero Node.js)
 */
import { connectControls } from "../ui-kit/agent.js";

const rootPrefix = document.body.dataset.root || "./";
const pageConfig = JSON.parse(document.body.dataset.pageConfig || "{}");

let canvasObserver;
let activeRuntime = null;
let activeInstance = null;
let forceScalar = new URLSearchParams(window.location.search).get("variant") === "scalar";

window.addEventListener("gpui-theme", () => {
  const mode = document.documentElement.dataset.theme;
  if (activeInstance) {
    const dark = document.getElementById("ctrl-dark");
    if (dark) {
      dark.checked = mode === "dark";
      dark.dispatchEvent(new Event("input"));
    } else activeInstance.setPropI32(1, mode === "dark" ? 1 : 0);
  }
});

function initSearch() {
  const input = document.getElementById("site-search");
  const box = document.getElementById("search-results");
  const status = document.getElementById("search-status");
  if (!input || !box || !status) return;
  const host = input.parentElement;
  const results = connectControls(box);
  // Setting scrollTop after replacing rows can force synchronous layout.
  // Reset only after actual scrolling, including keyboard focus movement.
  let scrolled = false;
  box.addEventListener("scroll", () => { scrolled = box.scrollTop !== 0; });
  const normalize = text => text.trim().toLowerCase().replace(/[-_ ]+/g, " ");
  let index;
  let loading = false;
  let dismissed = false;

  // The native searchbox controls a list of real links. Keep disclosure
  // metadata on the input without replacing its role or exposing the query.
  function publish(expanded, text) {
    if (expanded === box.hidden) box.hidden = !expanded;
    if (status.textContent !== text) status.textContent = text;
    const state = JSON.stringify({disabled:input.disabled, filled:!!input.value, expanded});
    if (input.dataset.gpuiState !== state) input.dataset.gpuiState = state;
  }

  function hide() {
    if (box.firstChild) box.replaceChildren();
    publish(false, "");
  }

  function message(text) {
    if (box.firstChild?.textContent !== text || box.firstChild?.tagName !== "DIV") {
      const row = document.createElement("div");
      row.className = "search-item";
      row.textContent = text;
      box.replaceChildren(row);
    }
    publish(true, text);
  }

  function link(item) {
    if (item.link) return item.link;
    const a = document.createElement("a");
    a.className = "search-item";
    a.dataset.gpuiId = "search-hit-" + encodeURIComponent(item.id);
    a.href = rootPrefix + item.route;
    a.textContent = item.name;
    const sm = document.createElement("small");
    sm.textContent = [item.category, item.symbols.join(", ")].filter(Boolean).join(" · ");
    a.appendChild(sm);
    // A retained reference to a removed result must not activate it.
    a.addEventListener("click", event => {
      if (!a.isConnected || a.parentElement !== box || box.hidden) event.preventDefault();
    });
    item.link = a;
    return a;
  }

  function render() {
    const term = normalize(input.value);
    if (!term || dismissed || input.disabled) {
      hide();
      return;
    }
    if (!index) {
      message("Loading results…");
      load();
      return;
    }
    // Stable ordering within each rank. Only materialize visible links.
    const ranks = [[], [], [], [], []];
    for (const item of index) {
      const rank = item.title === term ? 0 :
        item.keys.includes(term) ? 1 :
        item.title.startsWith(term) ? 2 :
        item.title.includes(term) ? 3 :
        item.words.includes(term) ? 4 : -1;
      if (rank >= 0 && ranks[rank].length < 10) ranks[rank].push(item);
    }
    const hits = ranks.flat().slice(0, 10);
    if (!hits.length) return message("No matches");
    if (hits.length !== box.childElementCount ||
        hits.some((item, i) => item.link !== box.children[i])) {
      box.replaceChildren(...hits.map(link));
      // A caller may inspect a hit before the next observer delivery.
      results.refresh();
      if (scrolled) {
        box.scrollTop = 0;
        scrolled = false;
      }
    }
    publish(true, hits.length + (hits.length === 1 ? " result" : " results") +
      " shown. Use the arrow keys to navigate.");
  }

  async function load() {
    if (loading || index) return;
    loading = true;
    try {
      const file = document.getElementById("kit-gallery") ? "gallery-search.json" : "search-index.json";
      const resp = await fetch(rootPrefix + "assets/" + file, {credentials:"same-origin"});
      if (!resp.ok) throw Error("Search index unavailable");
      const rows = await resp.json();
      index = rows.map(item => ({
        ...item, title:normalize(item.name), words:normalize(item.search),
        keys:[normalize(item.id), ...item.symbols.filter(s => s.startsWith("gpui_") || s.startsWith("GPUI_")).map(normalize)]
      }));
      if (document.activeElement === input) render();
    } catch {
      if (!dismissed && document.activeElement === input && input.value.trim()) {
        message("Search unavailable. Edit your search to retry.");
      }
    } finally {
      loading = false;
    }
  }

  hide();
  new MutationObserver(() => {
    if (input.disabled) hide();
    else publish(!box.hidden, status.textContent);
  }).observe(input, {attributes:true, attributeFilter:["disabled"]});
  input.addEventListener("input", () => { dismissed = false; render(); });
  input.addEventListener("click", () => {
    if (box.hidden && input.value.trim()) { dismissed = false; render(); }
  });
  input.addEventListener("focus", event => {
    if (box.contains(event.relatedTarget)) return;
    dismissed = false;
    load();
    if (input.value) render();
  });
  if (document.activeElement === input) load();
  host.addEventListener("keydown", event => {
    if (event.defaultPrevented || event.isComposing || event.altKey || event.ctrlKey || event.metaKey || event.shiftKey) return;
    if (event.key === "Escape" && !box.hidden) {
      event.preventDefault();
      dismissed = true;
      input.focus();
      hide();
      return;
    }
    if (box.contains(event.target) && (event.key === "Home" || event.key === "End")) {
      event.preventDefault();
      (event.key === "Home" ? box.firstElementChild : box.lastElementChild)?.focus();
      return;
    }
    if (event.key === "ArrowDown" || event.key === "ArrowUp") {
      if (box.hidden && input.value.trim()) { dismissed = false; render(); }
      const first = box.querySelector("a");
      if (!first) return;
      event.preventDefault();
      const next = event.key === "ArrowDown"
        ? (event.target === input ? first : event.target.nextElementSibling)
        : (event.target === input ? box.lastElementChild : event.target.previousElementSibling);
      (next || input).focus();
    } else if (event.key === "Enter" && event.target === input && !box.hidden) {
      event.preventDefault();
      const first = box.querySelector("a");
      if (first) first.click();
      else if (loading) message("Loading results… Press Enter when results appear.");
    }
  });
  host.addEventListener("focusout", event => {
    if (!host.contains(event.relatedTarget)) hide();
  });
  box.addEventListener("click", event => {
    if (event.target.closest("a")) hide();
  });
  document.addEventListener("click", event => {
    if (!box.hidden && !host.contains(event.target)) hide();
  });
}

function wireCopyButtons() {
  for (const btn of document.querySelectorAll("[data-copy-target]")) {
    if (btn.closest(".native-guide")) {
      btn.dataset.gpuiId = "copy-" + btn.dataset.copyTarget;
      connectControls(btn);
    }
    const idle = btn.textContent;
    const status = document.getElementById(btn.dataset.copyTarget + "-feedback");
    let generation = 0, reset;
    btn.addEventListener("click", async () => {
      const target = document.getElementById(btn.dataset.copyTarget);
      if (!target) return;
      const request = ++generation;
      clearTimeout(reset);
      btn.textContent = idle;
      if (status) status.textContent = "";
      let result;
      try {
        await navigator.clipboard.writeText(target.textContent || "");
        result = "Copied!";
      } catch {
        result = "Copy blocked";
      }
      if (generation !== request) return;
      btn.textContent = result;
      if (status) status.textContent = result;
      reset = setTimeout(() => {
        btn.textContent = idle;
        if (status) status.textContent = "";
      }, 1200);
    });
  }
}

function parseHashConfig() {
  const h = window.location.hash || "";
  if (!h.startsWith("#cfg=")) return {};
  try {
    const params = new URLSearchParams(h.slice(5));
    const out = {};
    for (const [k, v] of params.entries()) {
      const num = Number(v);
      if (Number.isFinite(num)) out[k] = num;
    }
    return out;
  } catch {
    return {};
  }
}

function writeHashConfig(values) {
  const params = new URLSearchParams();
  for (const [k, v] of Object.entries(values)) {
    params.set(k, String(v));
  }
  const hash = "#cfg=" + params.toString();
  history.replaceState(null, "", hash);
}

async function loadDemoRuntime(forceScalar) {
  const { loadGpuiWasmModule } = await import("../wasm/gpui-c.js");
  return await loadGpuiWasmModule({baseDir: `${rootPrefix}wasm`, forceScalar});
}

function loadLabControls() {
  const template = document.getElementById("lab-controls");
  if (!template) return;
  return new Promise((resolve, reject) => {
    // Import the versioned, integrity-pinned module only when the lab opens.
    const script = document.importNode(template.content.firstElementChild, true);
    script.onload = resolve;
    script.onerror = () => reject(Error("Benchmark controls failed to load. Reload to retry."));
    document.head.append(script);
  });
}

async function mountInteractiveDemo() {
  const canvas = document.getElementById("gpui-demo-canvas");
  if (!canvas) return;
  const statusEl = document.getElementById("demo-status");
  const telEl = document.getElementById("demo-telemetry");
  const errEl = document.getElementById("demo-error");
  const a11yNodesEl = document.getElementById("a11y-mirror-nodes");
  const remount = !!activeInstance;
  const switcher = document.getElementById("scene-tabs");
  function notify(detail) {
    if (switcher) canvas.dispatchEvent(new CustomEvent("gpui-mount", {detail}));
  }
  if (switcher) {
    window.__gpuiDocs = null;
    notify(null);
  }

  if (activeInstance) {
    activeInstance.destroy();
    activeInstance = null;
  }

  if (statusEl) statusEl.textContent = `Loading verified WASM (${forceScalar ? "Scalar" : "Auto SIMD128"})...`;
  if (errEl) { errEl.hidden = true; errEl.textContent = ""; }

  const varBtn = document.getElementById("variant-toggle");
  if (varBtn) varBtn.disabled = true;
  try {
    // Both dependencies must be ready before emitting gpui-benchmark-ready.
    [activeRuntime] = await Promise.all([loadDemoRuntime(forceScalar), loadLabControls()]);
  } catch (err) {
    notify(false);
    if (errEl) {
      errEl.hidden = false;
      errEl.textContent = String(err);
    }
    if (statusEl) statusEl.textContent = "Demo verification or load failed";
    return;
  } finally {
    if (varBtn) varBtn.disabled = false;
  }

  if (varBtn) varBtn.textContent = activeRuntime.meta.hasSimd128 ? "SIMD128" : "Scalar";

  const selfRc = activeRuntime.exports.gpui_wasm_self_test();
  const initialScene = switcher
    ? Number(switcher.querySelector('[aria-selected="true"]').dataset.sceneTab)
    : pageConfig.scene_id ?? 0;

  canvasObserver?.disconnect();
  const fluid = initialScene >= 100;
  const fit = () => Math.max(280, Math.min(760, canvas.parentElement.clientWidth));
  const inspector = document.querySelector(".studio .inspector, #scene-panel details");
  canvas.dataset.captureWheel = [110,111].includes(initialScene) ? "1" : "0";
  let syncProps;
  const rangeFormat = initialScene === 110 ? new Intl.NumberFormat("en-US") : null;
  let lastRange = "";
  const mount = () => activeRuntime.mountCanvas(canvas, {
    width: fluid ? fit() : pageConfig.width || 760,
    height: pageConfig.height || 360,
    sceneId: initialScene,
    measureHash: !inspector || inspector.open,
    a11yRoot: a11yNodesEl,
    dialogOverlay: initialScene === 108,
    onFrame(t) {
      // Match the actual C hitboxes, including fractional bounds on resize.
      const tabs = initialScene === 106 ? a11yNodesEl?.firstElementChild : null;
      if (t.rendered && tabs?.getAttribute("role") === "tablist" && tabs._canvasWidth !== canvas.width) {
        tabs._canvasWidth = canvas.width;
        const ex = activeRuntime.exports;
        tabs.style.marginTop = ex.gpui_web_a11y_bound(t.handle, 0, 1) + "px";
        tabs.style.height = ex.gpui_web_a11y_bound(t.handle, 0, 3) + "px";
        for (let i = 0; i < tabs.children.length; ++i) {
          const bound = axis => ex.gpui_web_a11y_bound(t.handle, i, axis) + "px";
          Object.assign(tabs.children[i].style, {
            left:bound(0), top:bound(1), width:bound(2), height:bound(3)
          });
        }
      }
      if (t.rendered && initialScene === 107 && a11yNodesEl?.firstElementChild?.tagName === "H3") {
        const ex = activeRuntime.exports;
        const first = a11yNodesEl.firstElementChild;
        const expanded = ex.gpui_web_a11y_flags(t.handle, 0) & 8;
        if (first._width !== canvas.width) {
          first._width = canvas.width;
          a11yNodesEl.querySelectorAll("h3").forEach((heading, i) => {
            const bound = axis => ex.gpui_web_a11y_bound(t.handle, i, axis) + "px";
            Object.assign(heading.style, {left:bound(0), top:bound(1), width:bound(2), height:bound(3)});
          });
        } else if (first._expanded !== expanded) {
          // Only the second header moves when the first answer changes.
          const second = a11yNodesEl.querySelector("h3 ~ h3");
          if (second) second.style.top = ex.gpui_web_a11y_bound(t.handle, 1, 1) + "px";
        }
        first._expanded = expanded;
      }
      syncProps?.();
      const list = rangeFormat && a11yNodesEl?.firstElementChild;
      if (list && t.rendered) {
        const {firstRow, endRow, rowCount} = JSON.parse(list.dataset.gpuiState);
        const range = `${firstRow}-${endRow}`;
        if (range !== lastRange) {
          lastRange = range;
          list.dataset.range = `Rows ${rangeFormat.format(firstRow+1)}–${rangeFormat.format(endRow)} of ${rangeFormat.format(rowCount)}`;
        }
      }
      if (telEl && (!inspector || inspector.open)) {
        const gsapInfo = activeRuntime.meta.hasGsap
          ? ` | GSAP-C: ON (bindings=${activeRuntime.exports.gpui_web_gsap_live_bindings(t.handle)}, active=${activeRuntime.exports.gpui_web_gsap_active_tweens(t.handle)})`
          : " | GSAP-C: OFF (built-in spring)";
        telEl.textContent =
          `Variant: ${activeRuntime.meta.variant.toUpperCase()} (${(activeRuntime.meta.wasmBytes / 1024).toFixed(1)} KB)` +
          ` | Frame: ${t.frameMs.toFixed(2)} ms | Heap Allocs: ${t.allocs}` +
          ` | Idle Skips: ${t.idleSkips} | A11y Nodes: ${t.a11yCount}` +
          ` | Self-Test: ${selfRc === 0 ? "PASS" : "FAIL"}` +
          ` | FB Hash: 0x${t.fbHash.toString(16).padStart(8, "0")}${gsapInfo}`;
      }
    }
  });

  try {
    activeInstance = mount();
  } catch (error) {
    notify(false);
    if (errEl) { errEl.hidden = false; errEl.textContent = String(error); }
    if (statusEl) statusEl.textContent = "Canvas unavailable";
    return;
  }
  if (statusEl) {
    statusEl.textContent = `WebAssembly ready · ${activeRuntime.meta.variant.toUpperCase()}`;
  }

  if (inspector) inspector.ontoggle = () => {
    if (!activeInstance) return;
    activeInstance.measureHash = inspector.open;
    if (inspector.open) activeInstance.requestFrame();
  };
  if (fluid) {
    canvasObserver = new ResizeObserver(() => activeInstance?.resize(fit(), pageConfig.height));
    canvasObserver.observe(canvas.parentElement);
  }
  /* Apply URL hash config for non-sensitive typed controls */
  const hashCfg = parseHashConfig();
  const currentValues = {};
  const studio = canvas.closest(".studio");
  const ctrlInputs = [...document.querySelectorAll("[data-prop-id]")];
  const isDark = document.documentElement.dataset.theme === "dark";
  if (!document.getElementById("ctrl-dark") && !isDark) activeInstance.setPropI32(1, 0);
  // Set bounds before the value when restoring a shared slider.
  ctrlInputs.sort((a,b) => Number(a.dataset.propKey === "value") - Number(b.dataset.propKey === "value"));

  for (const el of ctrlInputs) {
    const propId = Number(el.dataset.propId);
    const kind = el.dataset.propKind;
    const key = el.dataset.propKey;
    const valEl = document.getElementById(`val-${key}`);

    if (key === "dark") el.checked = isDark;
    if (key in hashCfg) {
      if (el.type === "checkbox") el.checked = hashCfg[key] !== 0;
      else el.value = String(hashCfg[key]);
    }

    const applyValue = () => {
      const num = el.type === "checkbox" ? (el.checked ? 1 : 0) : Number(el.value);
      if (key === "min" || key === "max") {
        document.getElementById("ctrl-value")[key] = num;
      }
      currentValues[key] = num;
      if (valEl) valEl.textContent = String(num);
      if (kind === "f32") activeInstance.setPropF32(propId, num);
      else activeInstance.setPropI32(propId, num);
    };
    applyValue();
    if (key === "scroll" && rangeFormat && key in hashCfg) {
      // Recover the exact offset even when the range input or float32 rounds.
      const list = a11yNodesEl.firstElementChild;
      if (list) activeInstance.scrollBy(list.dataset.gpuiId, hashCfg[key] - activeInstance.getProp(key));
    }
    el.oninput = applyValue;
    el.onchange = applyValue;
  }

  // Capture restored values in the first agent snapshot.
  const binding = studio && connectControls(studio);
  // A variant switch reuses the existing observer and its stable IDs.
  if (remount) binding?.refresh();
  syncProps = () => {
    for (const el of ctrlInputs) {
      const key = el.dataset.propKey;
      if (!["tab","expanded","undo_expanded","open","checked","on","value","scroll","val","dark"].includes(key)) continue;
      const id = Number(el.dataset.propId);
      const n = key === "scroll" && rangeFormat ? activeInstance.getProp(key) :
        el.dataset.propKind === "f32" ? Math.round(activeInstance.getPropF32(id)) : activeInstance.getPropI32(id);
      if (n === currentValues[key]) continue;
      currentValues[key] = n;
      if (el.type === "checkbox") el.checked = !!n;
      else el.value = String(n);
      const label = document.getElementById("val-" + key);
      if (label) label.textContent = String(n);
      // Only this typed input changed. Leave pending sibling mutations queued.
      binding?.refreshSubtree(el);
    }
  };
  for (const btn of document.querySelectorAll("[data-action-id]")) {
    btn.onclick = () => activeInstance.triggerAction(Number(btn.dataset.actionId));
  }

  const resetBtn = document.getElementById("btn-reset-demo");
  if (resetBtn) {
    resetBtn.onclick = () => {
      activeInstance.triggerAction(1);
      for (const el of ctrlInputs) {
        const defVal = el.dataset.defaultVal;
        if (el.type === "checkbox") el.checked = el.dataset.propKey === "dark" ? document.documentElement.dataset.theme === "dark" : defVal === "1";
        else el.value = defVal;
        el.dispatchEvent(new Event("input"));
      }
      history.replaceState(null, "", window.location.pathname + window.location.search);
    };
  }

  const shareBtn = document.getElementById("btn-share-demo");
  if (shareBtn) {
    shareBtn.onclick = () => {
      writeHashConfig(currentValues);
      shareBtn.textContent = "URL Updated!";
      setTimeout(() => { shareBtn.textContent = "Share Config"; }, 1200);
    };
  }

  if (document.getElementById("btn-run-benchmarks")) {
    document.dispatchEvent(new CustomEvent("gpui-benchmark-ready", {detail:activeRuntime}));
  }

  /* Expose clean test hook for automated Node-free browser verification */
  window.__gpuiDocs = {
    runtime: activeRuntime,
    instance: activeInstance,
    pageConfig
  };
  notify(window.__gpuiDocs);
}

function initDocs() {
  const menuBtn = document.getElementById("menu-toggle");
  const sidebar = document.getElementById("sidebar");
  if (menuBtn && sidebar) {
    const compact = matchMedia("(max-width:900px)");
    const dismiss = document.getElementById("menu-dismiss");
    const trigger = connectControls(menuBtn);
    connectControls(dismiss);
    connectControls(sidebar);
    // Account for wrapped controls and text zoom without measuring on each click.
    const header = menuBtn.closest(".topbar");
    const geometry = new ResizeObserver(entries => {
      if (compact.matches) {
        const bar = entries.find(entry => entry.target === header);
        if (bar) {
          const height = bar.borderBoxSize?.[0]?.blockSize ?? header.offsetHeight;
          document.documentElement.style.setProperty("--compact-header", height + "px");
        }
        if (sidebar.classList.contains("open") && sidebar.contains(document.activeElement))
          document.activeElement.scrollIntoView({block:"nearest", behavior:"instant"});
      }
    });
    geometry.observe(header);
    const current = sidebar.querySelector('a[aria-current="page"]');
    if (current && sidebar.offsetWidth && !menuBtn.offsetWidth) {
      const bottom = current.getBoundingClientRect().bottom - sidebar.getBoundingClientRect().bottom;
      if (bottom > 0) sidebar.scrollTop += bottom + 16;
    }
    function setMenu(open) {
      if (open === sidebar.classList.contains("open")) return;
      sidebar.classList.toggle("open", open);
      dismiss.hidden = !open;
      menuBtn.setAttribute("aria-expanded", String(open));
      trigger.refresh();
      if (!open) geometry.unobserve(sidebar);
      if (open) {
        geometry.observe(sidebar);
        const group = current?.closest("details");
        if (group) group.open = true;
        const target = current || sidebar.querySelector("a");
        target?.focus({preventScroll:true});
        target?.scrollIntoView({block:"center", behavior:"instant"});
      }
    }
    function closeMenu() {
      setMenu(false);
      menuBtn.focus({preventScroll:true});
    }
    compact.addEventListener("change", () => setMenu(false));
    menuBtn.addEventListener("click", () => {
      if (!compact.matches) return;
      if (sidebar.classList.contains("open")) closeMenu();
      else setMenu(true);
    });
    dismiss.addEventListener("click", () => { if (!dismiss.hidden) closeMenu(); });
    sidebar.addEventListener("click", event => {
      if (event.target.closest("a")) setMenu(false);
    });
    document.addEventListener("keydown", event => {
      if (event.key === "Escape" && sidebar.classList.contains("open")) {
        closeMenu();
      }
    });
    document.addEventListener("focusin", event => {
      if (sidebar.classList.contains("open") && event.target !== menuBtn && event.target !== dismiss &&
          !sidebar.contains(event.target)) setMenu(false);
    });
  }
  if (document.getElementById("field-views")) connectControls(document.getElementById("main-content"));
  const catalog = document.querySelector(".native-catalog");
  if (catalog) {
    // If the preceding classic preview script failed, keep static links
    // and themed images usable without exposing nonfunctional controls.
    const filter = catalog.querySelector("header");
    if (filter.hidden) {
      filter.remove();
      const restore = () => {
        const theme = document.documentElement.dataset.theme === "light" ? "light" : "dark";
        for (const node of document.querySelectorAll(".native-guide [data-light][data-dark]")) {
          const src = node.dataset[theme];
          const link = node.closest("a");
          if (node === link) link.href = src;
          link.querySelector("img").src = src;
          link.dataset.gpuiTheme = theme;
        }
      };
      restore();
      window.addEventListener("gpui-theme", restore);
    }
    connectControls(catalog);
    connectControls(document.getElementById("native-viewer"));
    const account = document.querySelector(".native-guide #account");
    if (account) connectControls(account);
    connectControls(document.querySelector('.native-path a[href="#components"]'));
  }
  const iosGuide = document.querySelector('[data-gpui-id="agent-ios-account"]');
  if (iosGuide) connectControls(iosGuide);
  const themeBtn = document.getElementById("theme-toggle");
  if (themeBtn) connectControls(themeBtn);
  const varBtn = document.getElementById("variant-toggle");
  if (varBtn) {
    varBtn.addEventListener("click", () => {
      forceScalar = !forceScalar;
      if (document.getElementById("kit-demo") || document.getElementById("perf-tabs")) {
        const url = new URL(location.href);
        url.searchParams.set("variant", forceScalar ? "scalar" : "auto");
        location.assign(url);
        return;
      }
      mountInteractiveDemo();
    });
  }

  const split = document.getElementById("compare-position");
  if (split) {
    const stage = split.closest("figure").querySelector(".compare-stage");
    const update = () => {
      const value = split.valueAsNumber;
      stage.style.setProperty("--split", value + "%");
      stage.toggleAttribute("data-edge", value === 0 || value === 100);
      split.setAttribute("aria-valuetext", value + "% C, " + (100 - value) + "% RS");
      split.dataset.gpuiState = JSON.stringify({value, disabled:split.disabled});
    };
    const drag = event => {
      const rect = stage.getBoundingClientRect();
      const before = split.value;
      split.valueAsNumber = Math.round(100 * (event.clientX - rect.left) / rect.width);
      if (before !== split.value) split.dispatchEvent(new Event("input", {bubbles:true}));
    };
    stage.addEventListener("pointerdown", event => {
      if (!event.isPrimary || event.button !== 0 || split.disabled) return;
      event.preventDefault();
      stage.setPointerCapture(event.pointerId);
      split.focus({preventScroll:true});
      drag(event);
    });
    stage.addEventListener("pointermove", event => {
      if (event.isPrimary && stage.hasPointerCapture(event.pointerId)) drag(event);
    });
    stage.addEventListener("pointerup", event => {
      if (!event.isPrimary || !stage.hasPointerCapture(event.pointerId)) return;
      drag(event);
      split.dispatchEvent(new Event("change", {bubbles:true}));
    });
    split.addEventListener("input", update);
    update();
  }
  initSearch();
  wireCopyButtons();
  if (!initPerformance()) mountInteractiveDemo();
}

// Native guides let the browser resolve #components before this module arrives.
if (document.readyState !== "loading" && document.querySelector(".native-catalog")) {
  queueMicrotask(initDocs);
} else {
  document.addEventListener("DOMContentLoaded", initDocs, {once:true});
}

window.addEventListener("pagehide", event => {
  if (event.persisted) return;
  if (activeInstance) {
    activeInstance.destroy();
    activeInstance = null;
  }
});
"""


def render_prop_controls(props: list, actions: list) -> tuple[str, str]:
    parts = []
    for p in props:
        pid = p["id"]
        key = html.escape(p["key"])
        lbl = html.escape(p["label"])
        kind = html.escape(p["kind"])
        defv = p["default"]
        if p["type"] == "bool":
            chk = " checked" if defv else ""
            parts.append(
                f'<div class="ctrl-row check">'
                f'<label for="ctrl-{key}">{lbl}</label>'
                f'<input id="ctrl-{key}" type="checkbox" data-gpui-part="property" data-gpui-key="{key}" data-prop-id="{pid}" data-prop-kind="{kind}" data-prop-key="{key}" data-default-val="{defv}"{chk}>'
                f'</div>'
            )
        elif p["type"] == "range":
            parts.append(
                f'<div class="ctrl-row">'
                f'<label for="ctrl-{key}"><span>{lbl}</span><span id="val-{key}">{defv}</span></label>'
                f'<input id="ctrl-{key}" type="range" min="{p["min"]}" max="{p["max"]}" step="{p["step"]}" value="{defv}" '
                f'data-gpui-part="property" data-gpui-key="{key}" data-prop-id="{pid}" data-prop-kind="{kind}" data-prop-key="{key}" data-default-val="{defv}">'
                f'</div>'
            )
        elif p["type"] == "select":
            opts = []
            for o in p["options"]:
                sel = " selected" if o["v"] == defv else ""
                opts.append(f'<option value="{o["v"]}"{sel}>{html.escape(o["t"])}</option>')
            parts.append(
                f'<div class="ctrl-row">'
                f'<label for="ctrl-{key}">{lbl}</label>'
                f'<select id="ctrl-{key}" data-gpui-part="property" data-gpui-key="{key}" data-prop-id="{pid}" data-prop-kind="{kind}" data-prop-key="{key}" data-default-val="{defv}">{"".join(opts)}</select>'
                f'</div>'
            )

    if actions:
        act_btns = [f'<button type="button" class="btn-primary" data-gpui-part="action" data-gpui-action="{a["id"]}" data-action-id="{a["id"]}">{html.escape(a["label"])}</button>' for a in actions]
        parts.append(f'<div class="ctrl-actions">{"".join(act_btns)}</div>')

    tools = (
        '<div class="ctrl-actions">'
        '<button type="button" class="btn-ghost" id="btn-reset-demo" data-gpui-action="reset">Reset</button>'
        '<button type="button" class="btn-ghost" id="btn-share-demo" data-gpui-action="share">Share Config</button>'
        '</div>'
    )
    return "\n".join(parts), tools


def render_component_page(c: dict, prev_c, next_c, rp: str, captures=None) -> str:
    syms = " ".join(f"<code>{html.escape(s)}</code>" for s in c["symbols"])
    flags = ", ".join(c["required_flags"]) if c["required_flags"] else "None (default build)"
    plat_badges = (
        f'<span class="pill ok">Native: {html.escape(c["platforms"]["native"])}</span>'
        f'<span class="pill {"ok" if c["platforms"]["web_scalar"] == "complete" else "warn"}">Web Scalar: {html.escape(c["platforms"]["web_scalar"])}</span>'
        f'<span class="pill {"ok" if c["platforms"]["web_simd128"] == "complete" else "warn"}">Web SIMD128: {html.escape(c["platforms"]["web_simd128"])}</span>'
    )

    if c["browser_capable"]:
        ctrl_html, tools_html = render_prop_controls(c.get("props", []), c.get("actions", []))
        is_list = c["id"] == "virtual-list"
        is_tabs = c["id"] == "tabs"
        is_accordion = c["id"] == "accordion"
        layer = "tab-layer" if is_tabs else "accordion-layer" if is_accordion else "dialog-layer" if c["id"] == "dialog" else ""
        overlay = f'<div id="a11y-mirror-nodes" class="{layer}" data-gpui-part="controls"></div>' if layer else ""
        mirror = f"""<div class="a11y-mirror-nodes" id="a11y-mirror-nodes" data-gpui-part="controls" role="group" aria-label="Canvas controls"></div>"""
        navigation = ("""

  <div class="list-navigation">
    <div id="a11y-mirror-nodes" data-gpui-part="controls"></div>
    <span><kbd>↑</kbd> <kbd>↓</kbd> Scroll &nbsp; <kbd>Home</kbd> <kbd>End</kbd> Jump</span>
  </div>""" if is_list else "")
        if c["id"] == "dialog":
            navigation = """<div class="list-navigation"><span><kbd>Enter</kbd> Open or confirm</span>
    <span><kbd>Tab</kbd> Switch actions</span><span><kbd>Esc</kbd> Cancel</span></div>"""
        if is_accordion:
            navigation = """<div class="list-navigation"><span><kbd>Tab</kbd> Move between questions</span>
    <span><kbd>Enter</kbd> or <kbd>Space</kbd> Toggle answer</span></div>"""
        if is_tabs:
            navigation = """<div class="list-navigation"><span><kbd>←</kbd> <kbd>→</kbd> Switch tabs</span>
    <span><kbd>Home</kbd> <kbd>End</kbd> First / last</span></div>"""
        preview = f"""
<section class="studio" data-gpui-scope="{html.escape(c["id"])}" aria-label="Live WebAssembly Demo">
  <div class="studio-head"><strong>Preview</strong>{tools_html}</div>
  <div class="canvas-frame">
    <canvas id="gpui-demo-canvas" class="gpui-canvas" width="760" height="320" tabindex="0" aria-label="{html.escape(c["name"])} live canvas"></canvas>
    {overlay}
    <div id="demo-error" class="canvas-error" hidden></div>
  </div>
  {navigation}
  <div class="studio-controls" aria-label="Typed Property Controls">{ctrl_html}</div>
  <details class="inspector">
    <summary>Developer inspector</summary>
    <div class="badge-row">{plat_badges}</div>
    <strong id="demo-status">Loading WebAssembly...</strong>
    <div id="demo-telemetry" class="telemetry-bar">Waiting for first WASM frame...</div>
    {mirror if not is_list and not layer else ""}
  </details>
</section>

"""
    else:
        preview = f"""
<div class="callout warn">
  <strong>Native-Only Facility:</strong> {html.escape(c["summary"])}
  This entry is explicitly tracked in <code>docs/catalog.json</code> and excluded from browser-capable demo totals rather than faked with HTML replicas.
</div>
"""

    if c["id"] == "text-engine":
        preview += """
<h2 id="portable-font">Typography without a system font</h2>
<div class="account-shots">
<a href="../field/portable.png"><img loading="lazy" width="390" height="640" src="../field/portable.png" alt="Compact validation state with embedded Noto Sans"></a>
<div>
<p>GPUI-C uses a built-in subset of Noto Sans when no system face is loaded. The 121 glyphs include printable ASCII, Turkish letters and common symbols. Unsupported characters use the question mark.</p>
<p>Linux x86-64 and emulated Linux ARM64 produced identical images at 390 × 640 and 1120 × 760 without FreeType. The larger image matched the <a href="../field/win32.png">Windows capture under Wine</a> pixel for pixel. Android, macOS and iOS use the same fallback code. Their displays still need device tests.</p>
<p>Keep the <a href="ui_font.OFL.txt">SIL Open Font License</a> with distributed applications.</p>
</div>
</div>
<h3>First render of 107 characters</h3>
<div class="scroll-table"><table class="data-tbl">
<thead><tr><th>Size</th><th>Legacy bitmap</th><th>Noto scalar</th><th>Noto optimized</th></tr></thead>
<tbody>
<tr><td>14 px</td><td>84.19 µs</td><td>18.90 µs</td><td>12.75 µs</td></tr>
<tr><td>26 px</td><td>302.09 µs</td><td>445.67 µs</td><td>190.41 µs</td></tr>
</tbody></table></div>
<p>Median time to shape and rasterize into a fresh atlas on Linux x86-64. Each cell pools 606 samples. The two Noto implementations produced matching atlas hashes. Timing excludes engine creation and display submission. <a href="portable-font.json">Raw timings and hashes</a>.</p>
"""
    if c["id"] == "field":
        preview = field_views(captures) + """
<h2>Run the offline form</h2>
<pre><code>cmake --preset release-gsap
cmake --build --preset release-gsap --target account_app
./build/release-gsap/account_app --light
./build/release-gsap/account_app --wayland</code></pre>
<p>Use Tab or Shift+Tab to move, Backspace to delete and Enter to validate. The password field starts empty. The offline example draws one asterisk per character, keeps only the count and sends nothing. Linux defaults to X11. For Wayland, install the system xkbcommon development files before configuring. The Linux examples below use simulated window sizes. Verify mobile keyboards and input methods on a device.</p>
<h3 id="short-windows">When the keyboard takes up space</h3>
<p>The offline form stacks its fields at 320 × 240 and puts them side by side at 560 × 160. Both layouts keep the fields and button at least 44 logical units tall. Smaller windows scale down. Resizing cancels unfinished clicks and preserves keyboard focus.</p>
<div class="account-shots short-windows">
<a href="short.png"><img src="short.png" width="390" height="240" loading="lazy" alt="Light sign-in form with inline errors at 390 × 240"></a>
<a href="landscape.png"><img src="landscape.png" width="720" height="280" loading="lazy" alt="Dark form with side-by-side fields at 720 × 280"></a>
</div>
<p>At 390 × 240 the email field grew from 22 to 44 units. Median CPU redraw time rose from 71 to 80 µs and p95 from 322 to 1,228 µs in this run. These are headless Linux measurements with simulated window sizes. Device keyboard and touch behavior still need testing. <a href="low.png">560 × 160 preview</a> · <a href="viewports.json">Raw redraw timings and heights</a></p>
<h3 id="portable-edits">Typing Turkish letters</h3>
<p>The native demo accepts all 121 characters in the embedded font, including Çç, Ğğ, İı, Öö, Şş, Üü and ₺. Backspace removes one complete character. Unsupported characters, incomplete UTF-8 and input that exceeds a field limit leave the whole edit unchanged.</p>
<p>Email allows 127 UTF-8 bytes. The password field keeps only a character count, up to 127. Agent inspection exposes neither field value. Use sample data only. The form does not authenticate or check email delivery.</p>
<p>Appending and deleting <code>ş</code> took a median 22.50 ns in the email handler and 15.16 ns in the password handler on Linux x86-64. These batch averages exclude platform events and drawing. <a href="edits.json">Raw test timings</a>.</p>
<h3 id="android-account"><span id="appkit"></span>Native platform guides</h3>
<p>Choose a system for setup instructions, visual previews and device test results.</p>
""" + platforms.links(rp) + """
<p>Median headless redraw took 94 µs at 390 × 640 and 131 µs at 1120 × 760 on one Linux host. <a href="samples.json">Raw samples</a>. Five processes per view, ten warmup frames and 101 timed redraws each. Display latency is excluded.</p>
"""
    if c["id"] == "data-table":
        preview += f"""
<h2 id="cell-inspection">Read a visible cell</h2>
<p>Try this in the browser console after the first frame. It reads the first visible
record in the current viewport without scrolling or selecting anything.</p>
<pre><code>const inventory = window.__gpuiDocs.instance;
const row = inventory.describe().state.firstRow;
const cell = inventory.inspectTableCell(row, "record");
console.log(cell?.id, cell?.label, cell?.bounds, cell?.color);</code></pre>
<p>In your app, use the instance returned by <code>mountCanvas</code>. Row numbers start at zero.
Choose <code>record</code>, <code>subsystem</code>, <code>algorithm</code> or <code>status</code>.
Use <code>status</code> even when the compact header says State. Hidden columns, offscreen
rows and invalid requests return <code>null</code>. Cells are read-only. Keep the ID string
and call <code>inspect</code> again after scrolling because DOM elements can change records.
Read the snapshot’s <code>label</code> or the cell’s text content. Data cells use that
text as their accessible name and omit a separate <code>aria-label</code>.</p>
<p><a href="{rp}performance/#table-lookup">Compare lookup methods</a> ·
<a href="{rp}performance/#table-scroll">Measure scroll updates</a></p>
"""
    prev_link = f'<a href="{rp}{prev_c["route"]}">&larr; {html.escape(prev_c["name"])}</a>' if prev_c else "<span></span>"
    next_link = f'<a href="{rp}{next_c["route"]}">{html.escape(next_c["name"])} &rarr;</a>' if next_c else "<span></span>"

    return f"""
<h1>{html.escape(c["name"])}</h1>
<p class="lead">{html.escape(c["summary"])}</p>
{"" if c["browser_capable"] else '<div class="badge-row">' + plat_badges + '</div>'}
{preview}
<h2{' id="field-code"' if c["id"] == "field" else ""}>C23 Usage Example</h2>
<div class="code-head">
  <span>Header: <code>{html.escape(c["header"])}</code> · Source: <code>{html.escape(c["example_file"])}</code></span>
  <button type="button" class="btn-ghost" data-copy-target="code-snippet">Copy C</button>
</div>
<pre id="code-snippet"><code>{html.escape(c["snippet"])}</code></pre>

<h2{' id="field-api"' if c["id"] == "field" else ""}>API Surface &amp; Contract</h2>
<table class="data-tbl">
  <tbody>
    <tr><th>Public Symbols</th><td>{syms}</td></tr>
    <tr><th>Required Flags</th><td><code>{html.escape(flags)}</code></td></tr>
    <tr><th>Accessibility</th><td>{html.escape(c["a11y"])}</td></tr>
  </tbody>
</table>

<div class="callout warn">
  <strong>Common Mistake &amp; Fix:</strong> {html.escape(c["mistake"])}
</div>

<div class="pager">{prev_link}{next_link}</div>
"""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True)
    ap.add_argument("--web-dist", required=True)
    ap.add_argument("--out-dir", required=True)
    ap.add_argument("--base-path", default="/gpui-c/")
    args = ap.parse_args()

    root = os.path.abspath(args.root)
    web_dist = os.path.abspath(args.web_dist)
    out_dir = os.path.abspath(args.out_dir)
    base_path = norm_base(args.base_path)

    catalog_path = os.path.join(root, "docs", "catalog.json")
    catalog_doc = json.load(open(catalog_path, "r", encoding="utf-8"))
    components = catalog_doc["components"]
    version = catalog_doc["version"]
    rev = git_rev(root)

    from package_web import staged_output

    with staged_output(out_dir, root, [web_dist], site=True) as stage:
        count = generate_site(root, web_dist, stage, base_path, catalog_path, components, version, rev)
    print(f"[docs_site] Generated {count} routes in {out_dir} (base_path={base_path}, rev={rev}, zero Node.js)")


def verify_gdi_report(root, report):
    import hashlib
    import re

    frames = report["frames"]
    names = {f"{state}-{theme}.png" for state in ("email", "password", "errors")
             for theme in ("light", "dark")}
    if (report["width"], report["height"], report["scale"]) != (390, 640, 1):
        raise ValueError("Unexpected Win32 capture dimensions")
    if len(frames) != len(names) or {f["name"] for f in frames} != names:
        raise ValueError("Incomplete Win32 gallery")
    seen = set()
    for frame in frames:
        name = frame["name"]
        for platform, field in (("linux", "linux_sha256"), ("windows", "png_sha256")):
            if hashlib.sha256(Path(root, "docs", platform, name).read_bytes()).hexdigest() != frame[field]:
                raise ValueError(f"Stale {platform} reference for {name}")
        digest = frame["rgba_sha256"]
        count = frame["system_differences"]
        if (not re.fullmatch("[0-9a-f]{64}", digest) or digest in seen
                or type(count) is not int or not 0 <= count <= 390 * 640
                or any(type(frame[k]) is not int or frame[k] != 0
                       for k in ("embedded_differences", "gdi_differences"))):
            raise ValueError(f"Invalid Win32 comparison for {name}")
        seen.add(digest)


def verify_wayland_parity(root, report):
    import hashlib
    import re

    if (report["width"], report["height"], report["scale"], report["renderer"]) != (
            390, 640, 1, "headless pixman"):
        raise ValueError("Unexpected Wayland capture setup")
    frames = report["frames"]
    expected = {f"{name}-{theme}.png" for name in ("email", "password", "errors")
                for theme in ("dark", "light")}
    if len(frames) != len(expected) or {f["name"] for f in frames} != expected:
        raise ValueError("Incomplete Wayland comparison")
    seen = set()
    for frame in frames:
        name = frame["name"]
        source = Path(root, "docs/linux", name).read_bytes()
        if hashlib.sha256(source).hexdigest() != frame["source_sha256"]:
            raise ValueError(f"Stale Wayland reference for {name}")
        rgb = frame["rgb_sha256"]
        if (not re.fullmatch("[a-f0-9]{64}", rgb) or rgb in seen
                or type(frame["differing_pixels"]) is not int or frame["differing_pixels"] != 0
                or any(type(frame[k]) is not int or frame[k] < 1 for k in ("attempts", "verification_ns"))):
            raise ValueError(f"Invalid Wayland result for {name}")
        seen.add(rgb)


def copy_account_views(root, folder, platform, names):
    import hashlib
    import struct
    captures = {}
    source = Path(root) / "docs" / platform
    for device in names:
        frames = []
        for theme in ("light", "dark"):
            name = f"{device}-{theme}.png"
            png = (source / name).read_bytes()
            if png[:8] != bytes.fromhex("89504e470d0a1a0a") or png[12:16] != b"IHDR":
                raise ValueError(f"Expected a reference PNG for {name}")
            size = struct.unpack(">II", png[16:24])
            if not (320 <= size[0] < size[1] <= 2048):
                raise ValueError(f"Unexpected portrait dimensions for {name}")
            if frames and (size != first_size or png == first_png):
                raise ValueError(f"Expected distinct, equal-sized themes for {device}")
            first_size, first_png = size, png
            (folder / name).write_bytes(png)
            frames.append(name + "?v=" + hashlib.sha256(png).hexdigest()[:12])
        captures[device] = (*size, *frames)
    return captures


def generate_site(root, web_dist, out_dir, base_path, catalog_path, components, version, rev):
    os.makedirs(os.path.join(out_dir, "assets"), exist_ok=True)
    os.makedirs(os.path.join(out_dir, "wasm"), exist_ok=True)

    # Copy verified WASM distribution (EVERY manifest-listed file + metadata) into _site/wasm/
    man_path = os.path.join(web_dist, "manifest.json")
    if not os.path.isfile(man_path):
        sys.stderr.write(f"DOCS_FAIL: missing verified web distribution in {web_dist}\n")
        sys.exit(2)
    web_man = json.load(open(man_path, "r", encoding="utf-8"))
    copy_names = set(web_man.get("files", {}).keys()) | {
        "gpui-c-scalar.wasm", "gpui-c-simd128.wasm", "gpui-c.js", "gpui-c.d.ts",
        "manifest.json", "SHA256SUMS", "sbom.cdx.json", "provenance.json",
    }
    for fname in sorted(copy_names):
        if fname != os.path.basename(fname) or fname in (".", ".."):
            raise ValueError("Expected flat WASM package filenames")
        src = os.path.join(web_dist, fname)
        if os.path.isfile(src):
            shutil.copyfile(src, os.path.join(out_dir, "wasm", fname))

    # Write static CSS, ES module app, catalog, search index, and .nojekyll
    shutil.copyfile(Path(root) / "docs/kit-site/theme.js", Path(out_dir) / "assets/theme.js")
    write_file(os.path.join(out_dir, "assets", "styles.css"), build_styles_css() + platforms.STYLE + performance_page.STYLE)
    write_file(os.path.join(out_dir, "assets", "docs-app.js"), build_docs_app_js() + performance_page.JS)
    shutil.copyfile(catalog_path, os.path.join(out_dir, "assets", "catalog.json"))
    write_file(os.path.join(out_dir, ".nojekyll"), "\n")

    search_index = [
        {"id": route, "name": name, "category": "Guide", "route": route, "symbols": [],
         "search": f"{name} {keywords}".lower()}
        for route, name, keywords in GUIDES
    ]
    search_index.append({"id":"ui-kit-docs", "name":"UI Kit docs", "category":"Guide",
                         "route":"ui/", "symbols":[], "search":"ui kit docs forms templates login dashboard"})
    for c in components:
        blob = " ".join([c["name"], c["id"], c["category"], c["summary"]] + c["aliases"] + c["symbols"]).lower()
        search_index.append({
            "id": c["id"],
            "name": c["name"],
            "category": c["category"],
            "route": c["route"],
            "symbols": c["symbols"],
            "search": blob,
        })


    all_urls = [f"https://olgunozoktas.github.io{base_path}"]

    import hashlib
    preview_versions = {}
    previews = Path(out_dir) / "platforms/previews"
    previews.mkdir(parents=True, exist_ok=True)
    capture_sizes = set()
    shutil.copyfile(Path(root) / "scripts/native_previews.js", previews.parent / "previews.js")
    (previews / "light").mkdir(exist_ok=True)
    for item in components:
        if item["browser_capable"]:
            for prefix in ("", "light/"):
                filename = prefix + item["id"] + ".png"
                shutil.copyfile(Path(root) / "docs/previews" / filename, previews / filename)
                preview_versions[filename] = hashlib.sha256((previews / filename).read_bytes()).hexdigest()[:24]

    field_captures = {}
    for host, key, w, h in (("android", "portable", 390, 640), ("macos", "desktop", 1120, 760)):
        png = (Path(root) / "docs" / f"account-{key}.png").read_bytes()
        path = f"{key}.png?v={hashlib.sha256(png).hexdigest()[:12]}"
        field_captures[host] = {key: (w, h, path, path)}
    for slug, data in [*platforms.PLATFORMS.items(), ("design", None)]:
        route = f"platforms/{slug}/"
        folder = Path(out_dir) / route
        folder.mkdir(parents=True, exist_ok=True)
        if data:
            name, summary = data["name"], data["intro"]
            example = ""
            if slug == "ios":
                report = Path(root) / "reports/benchmarks/ios-account.json"
                shutil.copyfile(report, folder / "account.json")
                shutil.copyfile(Path(root) / "ports/ios/README.md", folder / "account.txt")
                captures = copy_account_views(root, folder, slug, ("iPhone", "iPad"))
                example = platforms.ios_example(json.loads(report.read_text()), captures)
            elif slug == "windows":
                report = Path(root) / "reports/benchmarks/account-gdi.json"
                evidence = json.loads(report.read_text())
                verify_gdi_report(root, evidence)
                shutil.copyfile(report, folder / report.name)
                captures = copy_account_views(root, folder, slug, ("email", "password", "errors"))
                example = platforms.windows_example(evidence, captures)
            elif slug == "linux":
                report = Path(root) / "reports/benchmarks/account-x11.json"
                shutil.copyfile(report, folder / report.name)
                captures = copy_account_views(root, folder, slug, ("email", "password", "errors"))
                evidence = report.with_name("account-wayland-parity.json")
                parity = json.loads(evidence.read_text())
                verify_wayland_parity(root, parity)
                shutil.copyfile(evidence, folder / evidence.name)
                example = platforms.linux_example(json.loads(report.read_text()), captures, parity)
            if slug in ("linux", "windows", "ios"):
                field_captures[slug] = captures
                capture_sizes.update((w, h) for w, h, *_ in captures.values())
            body = platforms.guide(slug, data, components, preview_versions, example)
            shutil.copyfile(Path(root) / "docs" / data["image"], folder / data["image"])
            if slug == "android":
                shutil.copyfile(Path(root) / "reports/benchmarks/android-ime.json", folder / "ime.json")
            keywords = data["search"]
        else:
            name, summary = "Open Design C vs RS", "Compare two outputs from the same Android guide markup."
            body = platforms.DESIGN
            keywords = "design panel comparison sidebar"
            for asset in ("design-c.png", "design-rs.png", "platform-panel.xml"):
                shutil.copyfile(Path(root) / "docs" / asset, folder / ("panel.txt" if asset.endswith(".xml") else asset))
        search_index.insert(0, {"id":route, "name":name, "category":"Native platforms",
                                "route":route, "symbols":[], "search":f"{name} {keywords}".lower()})
        write_file(folder / "index.html", page_shell(name, summary, route, base_path, components,
                                                     rev, version, body, {"scene_id": -1, "native_catalog": bool(data)}))
        all_urls.append(f"https://olgunozoktas.github.io{base_path}{route}")

    # Share the validated PNG dimensions with the render-blocking stylesheet.
    catalog_css = (Path(root) / "scripts/native_catalog.css").read_text(encoding="utf-8")
    ratios = "".join(
        f'.account-views [data-capture-size="{w}x{h}"] {{ --capture-ratio:calc({w} / {h}); }}\n'
        for w, h in sorted(capture_sizes))
    write_file(previews.parent / "catalog.css", catalog_css + ratios)

    choices = "".join(f'<option value="{c["scene_id"]}"{" selected" if c["id"] == "slider" else ""}>{html.escape(c["name"])}</option>'
                      for c in components if c["browser_capable"])
    from verify_kit import SITE_FILES, verify
    verify()
    with open(os.path.join(root, "ui-kit", "layout.html"), encoding="utf-8") as fragment:
        layout_example = fragment.read()
    with open(os.path.join(root, "docs/component-map.json"), encoding="utf-8") as f:
        coverage = json.load(f)
    write_file(os.path.join(out_dir, "assets", "search-index.json"), json.dumps(search_index, indent=2))
    gallery_index = []
    for slug, module in coverage["browser_examples"].items():
        name = slug.replace("-", " ").capitalize()
        gallery_index.append({"id": "kit-" + slug, "name": name, "category": "UI Kit",
                             "symbols": [module], "route": "ui-kit/#example-" + slug,
                             "search": f"{name.lower()} {slug} {module} ui kit"})
    write_file(os.path.join(out_dir, "assets", "gallery-search.json"), json.dumps(gallery_index + search_index, indent=2))
    write_file(os.path.join(out_dir, "ui-kit", "component-map.json"), json.dumps(coverage, indent=2))
    routes = {c["route"] for c in components if c["browser_capable"]}
    topic_links = []
    for entry in coverage["topics"]:
        route = entry["route"]
        if route not in routes and route != "ui-kit/#example-" + entry["id"]:
            raise ValueError("Unknown example route")
        topic_links.append(f'<a href="../{html.escape(route)}">{html.escape(entry["topic"])}</a>')
    kit_body = f"""
<h1>UI Kit &amp; agents</h1>
<p>Try a complete app layout or open the C playground to inspect a component as you interact.</p>
<nav class="kit-jumps" aria-label="Featured browser controls">
<a href="#kit-playground">C / WASM playground</a><a href="./README.md">Integration guide</a><a href="../ui/src/registry.json">Agent registry</a>
<a href="#example-app-shell">App shell</a><a href="#example-projects">Projects</a><a href="#example-tasks">My tasks</a><a href="#example-inbox">Inbox</a><a href="#example-invitations">Invitations</a><a href="#example-settings">Settings</a><a href="#example-login">Sign in</a><a href="#example-forgot-password">Forgot password</a>
<a href="#example-split-layout">Split layout</a><a href="#example-button-group">Buttons</a>
<a href="#example-date-range-picker">Date range</a><a href="#example-combobox">Combobox</a><a href="#example-directory">Directory</a>
<a href="#example-tag-input">Tag input</a><a href="#example-multi-select">Multi-select</a>
<a href="#example-range-slider">Range slider</a><a href="#example-rating">Rating</a>
<a href="#example-segmented-control">Segmented control</a><a href="#example-stepper">Stepper</a>
</nav>
<details><summary>Browse all {len(topic_links)} NSH reference topics</summary>
<p>Related examples across C/WASM and HTML. Each covers a subset of the upstream behavior. See the <a href="component-map.json">implementation map and limits</a>.</p>
<div class="kit-topics">{"".join(topic_links)}</div></details>
<p id="kit-startup">If examples stay empty, check that JavaScript is enabled and reload over HTTP or HTTPS.</p>
<section id="kit-gallery" class="gk gk-stack gk-gap-4">
<h2>Browser controls · {len(coverage["browser_examples"])} examples</h2>
<p>These examples use HTML controls with the same agent attributes. They work even when the WASM renderer is unavailable.</p>
<h3>Shared native and web theme</h3>
<p>The default C theme supplies 21 colors and dimensions in each mode. Switch themes above to compare form surfaces, button fills and focus rings. The browser uses system fonts. Native controls and mobile keyboards can differ.</p>
<p>Use <code>--gk-accent-primary</code> with <code>--gk-accent-primary-fg</code> for solid buttons. See the integration guide above for overrides.</p>
<h2>Application shell</h2>
<p>Explore a sample design studio. Below 600 px of available space, open Menu to switch views. In My tasks, add a third task to any column to try its page controls. Changes are local to this preview and reset on reload.</p>
<div id="app-shell"></div>
<h2>Notification inbox</h2>
<p>Select a notification to toggle its read status. Changes stay in this browser tab until reload.</p>
<div id="inbox"></div>
<h2>Account screens</h2>
<p>Try validation with sample data only. No account is accessed and no email is sent.</p>
<div id="account"></div>
<div id="buttons"></div>
<div id="period"></div>
<h2>Searchable combobox</h2>
<p>Find a city or country, then press Enter to choose.
<a href="../ui/combobox.html" data-gpui-id="kit-combobox-docs" data-gpui-component="link"
data-gpui-part="documentation" data-gpui-action="navigate" data-gpui-actions='["navigate"]'
data-gpui-state='{{"disabled":false}}'>Copy the component</a></p>
<div id="location-picker"></div>
<div id="directory"></div>
<div class="gk-grid gk-gap-4 kit-pair" id="choices"></div>
<div class="gk-grid gk-gap-4 kit-pair" id="scales"></div>
<div class="gk-grid gk-gap-4 kit-pair" id="steps"></div>
<h2>Fields</h2>
<a href="../ui/otp-input.html" data-gpui-id="kit-otp-docs" data-gpui-component="link" data-gpui-part="documentation" data-gpui-action="navigate" data-gpui-actions='["navigate"]' data-gpui-state='{{"disabled":false}}'>One-time code · Preview and download</a>
<p>Try a quantity from 1 to 99, a file name without path separators or a six-digit sample code. Paste a code with spaces or hyphens, or select digits to replace them. Fullwidth, Arabic-Indic and Persian digits are also accepted. Leave the field to check an incomplete code. Reset affects only its own card.</p>
<div class="gk-grid gk-gap-4" id="fields"></div>
<h2>Navigation and overlays</h2>
<div class="gk-grid gk-grid-cols-1 gk-md-grid-cols-2 gk-gap-4" id="navigation"></div>
<div class="gk-grid gk-grid-cols-1 gk-md-grid-cols-2 gk-gap-4" id="overlays"></div>
{layout_example}
<div class="gk-grid gk-grid-cols-1 gk-md-grid-cols-2 gk-gap-4" id="workspace"></div>
<h2>Documents and tools</h2>
<div class="gk-grid gk-grid-cols-1 gk-lg-grid-cols-2 gk-gap-4" id="documents"></div>
<h2>Media and drawing</h2>
<div class="gk-grid gk-grid-cols-1 gk-md-grid-cols-2 gk-gap-4" id="media"></div>
</section>
<section id="kit-playground" aria-labelledby="kit-playground-title">
<h2 id="kit-playground-title">C / WebAssembly playground</h2>
<p id="kit-status" role="status">Loading the renderer…</p>
<label for="kit-scene">Component</label>
<select disabled class="btn-ghost" id="kit-scene" data-gpui-part="scene-picker">{choices}</select>
<div id="kit-demo" class="kit-demo"></div>
<h3>Live component state</h3>
<pre><code id="kit-state">Loading WebAssembly…</code></pre>
</section>
<h2>Use the kit</h2>
<p>Load <a href="kit.css" download>kit.css</a> and import <a href="kit.js" download>kit.js</a> with <a href="agent.js" download>agent.js</a> in the same folder beside your packaged GPUI-C runtime. No build step is required.</p>
<pre><code>import {{ mountPanel }} from "./kit.js"
const panel = mountPanel(host, runtime, 103)
panel.instance.setPropF32(5, 72)
console.log(panel.instance.describe())
// Call panel.destroy() when unmounting.</code></pre>
<p>Compose with <code>gk-stack</code>, <code>gk-row</code>, <code>gk-grid</code>, <code>gk-gap-4</code> and <code>gk-rounded</code>. Override <code>--gk-unit</code>, <code>--gk-radius</code> and <code>--gk-accent</code> on your panel. CSS styles the host controls. Canvas pixels use the C theme.</p>
<h2>Agent contract</h2>
<p>Find a panel by <code>data-gpui-scope</code>. Read its canvas attributes <code>data-gpui-component</code>, <code>data-gpui-scene</code>, <code>data-gpui-state</code>, <code>data-gpui-props</code> and <code>data-gpui-actions</code>. The last three are JSON. Change a labeled input with <code>data-gpui-key</code> or click a <code>data-gpui-action</code> button. Verify the state after the next render.</p>
<p>Expand Canvas controls (Developer inspector in the component gallery) for named buttons and switches. Match <code>data-gpui-id</code> within a scene. Use <code>instance.activate(id)</code> for supported controls and check the return value. Read-only labels have no action. No screen coordinates or remote service required.</p>
"""
    write_file(os.path.join(out_dir, "ui-kit", "index.html"), page_shell(
        "UI Kit & Agents", "Live GPUI-C agent controls and utility classes", "ui-kit/", base_path,
        components, rev, version, kit_body, {}))
    kit_public = SITE_FILES
    for asset in kit_public:
        shutil.copyfile(os.path.join(root, "ui-kit", asset), os.path.join(out_dir, "ui-kit", asset))
    all_urls.append(f"https://olgunozoktas.github.io{base_path}ui-kit/")

    from component_contract import contracts
    write_file(os.path.join(out_dir, "components.json"), json.dumps(contracts(components), indent=2))
    lines = ["# GPUI-C", "", "WASM controls and properties: components.json",
             "UI Kit and browser-only controls: ui-kit/", "Scope to data-gpui-scope. Inspect data-gpui-state before and after acting.", ""]
    lines += [f"- {c['name']} ({c['id']}): {c['route']}" for c in components if c['browser_capable']]
    write_file(os.path.join(out_dir, "llms.txt"), "\n".join(lines) + "\n")
    with open(os.path.join(out_dir, "llms.txt"), "a", encoding="utf-8") as f:
        f.write("\n## Browser examples\n\n")
        for slug in coverage["browser_examples"]:
            f.write(f"- {slug}: ui-kit/#example-{slug}\n")

    # Independent, dependency-free download also used by native windows.
    agent_dir = os.path.join(out_dir, "agent-id")
    os.makedirs(agent_dir, exist_ok=True)
    for src in ("reports/benchmarks/agent-range.json", "reports/benchmarks/agent-append.json", "reports/benchmarks/agent-truncate.json", "reports/benchmarks/agent-patch.json", "examples/agent-id/agent_ui.h", "examples/agent-id/test_ui.c", "examples/agent-id/bench.c", "include/gpui/id_map.h", "reports/benchmarks/agent-map.json", "reports/benchmarks/agent-scale.json", "include/gpui/id_index.h", "examples/id_index.c", "LICENSE", "reports/benchmarks/agent-index.json"):
        shutil.copyfile(os.path.join(root, src), os.path.join(agent_dir, os.path.basename(src)))
    with open(os.path.join(agent_dir, "agent-index.json"), encoding="utf-8") as f:
        result = json.load(f)
    with open(os.path.join(agent_dir, "id_index.c"), encoding="utf-8") as f:
        example = f.read()
    agent_rows = "".join(f'<tr><td>{v["nodes"]}</td><td>{v["linear_median_ns"]:.2f}</td>'
                         f'<td>{v["agent_median_ns"]:.2f}</td><td>{v["speedup"]:.2f}×</td>'
                         f'<td>{v["header_ns"]:.2f}</td><td>{v["rebuild_ns"]:.1f}</td></tr>'
                         for v in result["results"])
    agent_table = f"""<div class="scroll-table"><table class="data-tbl">
<thead><tr><th>Nodes</th><th>Scan ns</th><th>Window ns</th><th>Scan / window</th><th>Header ns</th><th>Rebuild ns</th></tr></thead>
<tbody>{agent_rows}</tbody></table></div>"""
    with open(os.path.join(agent_dir, "agent-map.json"), encoding="utf-8") as f:
        map_data = json.load(f)
    with open(os.path.join(agent_dir, "agent-scale.json"), encoding="utf-8") as f:
        scale = json.load(f)
    map_rows = "".join(f'<tr><td>{r["ids"]:,}</td><td>{r["map"]["lookup_ns"]:.2f}</td>'
                       f'<td>{r["sorted"]["lookup_ns"]:.2f}</td><td>{r["lookup_speedup"]:.2f}×</td>'
                       f'<td>{r["map"]["bytes"]:,}</td></tr>' for r in map_data["results"])
    with open(os.path.join(agent_dir, "agent-patch.json"), encoding="utf-8") as f:
        paired = json.load(f)["summary"]
    full, patch = paired["full"], paired["patch"]
    patch_table = f"""<h2 id="patch">One million custom nodes</h2>
<p>Four paired runs on one EPYC 9V74 CPU thread. Each path contributed 24 warm frames per workload. The caller already knows which records changed.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Headless frame</th><th>Full p50 / p95 ms</th><th>Patch p50 / p95 ms</th></tr></thead><tbody>"""
    for key, label in (("unchanged", "Unchanged"), ("updated", "1,000 value changes")):
        patch_table += f'<tr><td>{label}</td>'
        for stats in (full[key], patch[key]):
            patch_table += f'<td>{stats["p50_ms"]:.3f} / {stats["p95_ms"]:.3f}</td>'
        patch_table += '</tr>'
    patch_table += f"""</tbody></table></div>
<p>Median peak RSS before structural changes was {full["stable_peak_kib"]:,.0f} KiB with full emission and {patch["stable_peak_kib"]:,.0f} KiB with patches. Both reserve the same virtual space. In that earlier release, removing 10,000 rows required full emission and took {full["shrunk_ms"]:.1f} ms after full updates and {patch["shrunk_ms"]:.1f} ms after patches. The spare buffer can incur first-touch costs. No per-node drawing or platform delivery is timed.</p>"""
    with open(os.path.join(agent_dir, "agent-truncate.json"), encoding="utf-8") as f:
        structural = json.load(f)["summary"]
    patch_table += """<h2 id="truncate">Removing 10,000 of one million rows</h2>
<p>After sparse updates, keeping the first 990,000 records in place avoided rebuilding their
index and touching most of the spare buffer. The last row measures a different task,
removing 10,000 records from the middle. Only an unchanged prefix qualifies for truncation.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr>
<th>History → operation</th><th>p50 / p95 ms</th><th>Peak MiB before → after</th>
<th>Minor faults</th><th>Next patch ms</th></tr></thead><tbody>"""
    for key, label in (("full", "Full → rebuild"), ("patch", "Sparse → rebuild"),
                       ("truncate", "Sparse → truncate"), ("middle", "Sparse → middle deletion")):
        row = structural[key]
        patch_table += (f'<tr><td>{label}</td><td>{row["p50_ms"]:.4f} / {row["p95_ms"]:.3f}</td>'
                        f'<td>{row["before_kib"]/1024:.1f} → {row["after_kib"]/1024:.1f}</td>'
                        f'<td>{row["minor_faults"]:,.1f}</td><td>{row["following_patch_ms"]:.3f}</td></tr>')
    patch_table += """</tbody></table></div>
<p>Eight processes per path on one EPYC 9V74 thread. The p95 is the maximum with this sample size.
Other columns show medians. Linux peak RSS is a process high-water mark. Headless frames include
presentation to the software backend, without per-node drawing or device transport.</p>
<p>Call <code>gpui_window_agent_truncate(win, revision, keep)</code> once during paint to retain
the first <code>keep</code> custom nodes unchanged. Keep their parents too. Use full emission for
reflow, reordering, widgets or recovery. Prefer visible rows when offscreen records are unnecessary.
<a href="../agent-id/agent-truncate.json">Raw trials and index measurements</a></p>"""
    with open(os.path.join(agent_dir, "agent-append.json"), encoding="utf-8") as f:
        refill = json.load(f)["summary"]
    patch_table += """<h2 id="append">Adding 10,000 rows to 990,000</h2>
<p>After shrinking a million custom labels, restore the removed IDs or add fresh ones.
Both paths check every final record and lookup outside the timer. Full emission rebuilds
the complete list. Append keeps the prefix in place.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr>
<th>IDs</th><th>Operation</th><th>p50 / p95 ms</th><th>Peak MiB before → after</th>
<th>Minor faults</th><th>Next patch ms</th></tr></thead><tbody>"""
    for keys, group in (("reuse", "Reused"), ("fresh", "Fresh")):
        for mode, label in (("full", "Full"), ("append", "Append")):
            row = refill[mode + "_" + keys]
            patch_table += (f'<tr><td>{group}</td><td>{label}</td>'
                            f'<td>{row["p50_ms"]:.3f} / {row["p95_ms"]:.3f}</td>'
                            f'<td>{row["before_kib"]/1024:.1f} → {row["after_kib"]/1024:.1f}</td>'
                            f'<td>{row["minor_faults"]:,.1f}</td><td>{row["next_ms"]:.3f}</td></tr>')
    patch_table += """</tbody></table></div>
<p>Eight headless Linux processes per case, one EPYC 9V74 thread. P95 is the maximum at this
sample size. Other measurements are medians. Peak RSS includes caller storage. Timing covers
batch construction and software frames without per-node drawing, GPU or device delivery.</p>
<p>Reserve the final count outside paint. Call <code>gpui_window_agent_append(win, revision, nodes, count)</code>
once in paint, with unique IDs and an unchanged custom prefix. Use full emission for recovery or
insertion in the middle. <a href="../agent-id/agent-append.json">Raw append trials</a></p>"""
    with open(os.path.join(agent_dir, "agent-range.json"), encoding="utf-8") as f:
        ranges = json.load(f)["summary"]
    patch_table += """<h2 id="range">Removing 10,000 rows from one million</h2>
<p>Where you delete matters. Removing the first rows shifts 990,000 records.
Removing the last rows leaves every surviving index intact. Compare the same
custom labels and update history with and without full re-emission.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr>
<th>Position</th><th>Rows shifted</th><th>Full p50 / p95 ms</th>
<th>Range p50 / p95 ms</th><th>Median paired speedup</th></tr></thead><tbody>"""
    for key, label, moved in (("front", "Front", 990000), ("middle", "Middle", 490000),
                              ("near", "Near end", 1000), ("tail", "End", 0)):
        row = ranges[key]
        patch_table += f'<tr><td>{label}</td><td>{moved:,}</td>'
        for mode in ("rebuild", "range"):
            patch_table += f'<td>{row[mode]["p50_ms"]:.3f} / {row[mode]["p95_ms"]:.3f}</td>'
        patch_table += f'<td>{row["paired_ratio"]:.1f}×</td></tr>'
    patch_table += """</tbody></table></div>
<p>Eight pairs per position on one Linux EPYC 9V74 thread. P95 is the slowest sample.
Headless software frames exclude layout, per-row drawing, GPU and device latency.</p>
<p>Use <code>gpui_window_agent_remove_range(win, revision, first, count)</code> only
when survivors keep their bounds, parents and values. Re-emit the tree when rows
move on screen. <a href="../agent-id/agent-range.json">Raw timings, faults and peak RSS</a></p>"""
    agent_body = f"""
<h1>Native ID Index</h1>
<p>Find a control by its 64-bit ID. Use the standalone header in C99 or C++11, or query the last frame presented by a GPUI-C window.</p>
<p><a class="btn-primary" href="id_map.h" download>Download id_map.h</a>
<a class="btn-ghost" href="agent_ui.h" download>Portable adapter</a> <a href="test_ui.c" download>Adapter test</a> <a href="bench.c" download>Benchmark</a></p>
<h2>Lookup at scale</h2>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>IDs</th><th>Map ns</th><th>Binary search ns</th><th>Speedup</th><th>Map bytes</th></tr></thead><tbody>{map_rows}</tbody></table></div>
<p>AMD EPYC 9V74, one CPU thread. Median of seven batches of 262,144 mixed queries with 25% misses. Memory counts retained index arrays. <a href="agent-map.json">Raw data</a></p>
<pre><code>gpui_id_map_t ids = {{0}};
if (gpui_id_map_reserve(&amp;ids, 1000000) == 0) {{
    int pos = gpui_id_map_insert(&amp;ids, gpui_map_key(1, 104));
    /* A nonnegative position indexes your application records. */
    (void)pos;
}}
gpui_id_map_destroy(&amp;ids);</code></pre>
<p>One headless GPUI-C window with {scale["nodes"]:,} semantic nodes measured {scale["mixed_lookup_ns_per_query"]:.2f} ns per mixed query. First publication took {scale["frame_ms"]["initial"]:.1f} ms. Updating 1,000 nodes while emitting the full tree took {scale["frame_ms"]["updated"]:.1f} ms. This single run excludes drawing individual widgets. Virtualize large views. <a href="agent-scale.json">Window data</a></p>
{patch_table}
<p>Call <code>gpui_window_agent_patch(win, revision, updates, count)</code> once during paint for a stable custom tree. Sort complete replacement records by previous position. Use zero updates for unchanged frames. Keep the original revision with delayed edits. Emit a full tree for built-in controls, structural changes other than tail removal or append, or recovery on the next frame.</p>
<p><a href="agent-patch.json">Paired samples</a> · Reproduce with <code>taskset -c 2 python3 scripts/bench_agent_patch.py</code> after a release build.</p>
<h2>Inspect and operate a control</h2>
<p>Read <code>gpui_window_agent_properties</code> and <code>gpui_window_agent_actions</code>. Queue one supported click, focus, checked state, expansion, slider value or tab selection on a clean window. Step the frame and inspect again. Use <code>gpui_window_agent_pixel</code> for composited pixels.</p>
<h3>Opening a native dialog</h3>
<p>Declare the topmost dialog before drawing background controls and whenever it changes.
Use its nonzero overlay ID throughout the opening and closing animation. Use zero
when the background becomes interactive again. A change cancels queued agent input.</p>
<pre><code>gpui_window_agent_set_modal(win, blocking ? 900ULL : 0ULL);</code></pre>
<p>While waiting for the matching overlay the agent snapshot is empty after presentation.
Covered native kit controls ignore pointer hits. Custom hit tests remain host-owned.
A late overlay cannot reverse a callback.</p>
<h3 id="dialog-actions">Confirm an action by ID</h3>
<p>Scene 108 starts closed. Activate Archive project (1030), then wait for the rendered frame.
The dialog (1031) describes the action. Its children are Cancel (1032) and Archive (1033).
Cancel receives native autofocus. If your host immediately moves focus to Archive,
the next paint reflects that choice. Escape and either choice return focus to the opener.
This preview does not change any project data.</p>
<pre><code>if (api.activate("1030")) {{
  api.stepNow(performance.now());
  const cancel = api.inspect("1032");
  if (cancel?.parentId === "1031" &amp;&amp; cancel.state.focused) api.activate(cancel.id);
}}</code></pre>
<p>Use the current instance and query again after every transition. A new dialog can reuse
the same numbers. <a href="../components/dialog/">Try the dialog</a> ·
<a href="../performance/#dialog-cpu">See timings</a></p>
<p>For a canvas overlay, pass <code>dialogOverlay: true</code> with a separate
<code>a11yRoot</code> aligned to the unscaled canvas. Give buttons absolute positioning.
The top-layer dialog needs absolute positioning with auto insets, no border, padding or
margin, and no maximum size. The host now positions controls before the first focus
event. Leave the option off for a standalone semantic mirror.</p>
<h3 id="accordion-actions">Open an answer by ID</h3>
<p>Use Tab to move between questions. Enter or Space toggles just the focused answer.
The <code>expanded</code> and <code>undo_expanded</code> properties are independent.
Each button exposes its state through <code>aria-expanded</code> and its answer
through <code>aria-controls</code>.</p>
<pre><code>// Scene 107, using the second header’s local ID
if (instance.setExpanded("1021", true)) {{
    instance.stepNow(performance.now());
    const open = instance.inspect("1021").state.expanded;
}}</code></pre>
<p>Repeated writes of the same value preserve focus. Multiple changes can share a
paint. Read the new bounds after presentation if the first answer changed.
If a host blur handler redirects focus outside the group before a header
can receive it, the toggle still commits. After paint both headers report
that they are unfocused.
<a href="../components/accordion/">Try the accordion</a> · <a href="../performance/#accordion-matrix">Compare individual calls</a> · <a href="../performance/#accordion-events">Event traces</a></p>
<h3 id="accordion-batch">Toggle several headers with one focus change</h3>
<p>Read <code>instance.describe()?.batchActions</code> or the JSON in
<code>data-gpui-batch-actions</code> on the canvas and header buttons.
Only Accordion (107) advertises this command. IDs belong to this mount.</p>
<pre><code>if (instance.describe()?.batchActions?.includes("activateMany")) {{
    const committed = instance.activateMany(["1020", "1021"]);
    if (committed) instance.stepNow(performance.now());
}}</code></pre>
<p>Pass a dense, nonempty array of the exact strings above. Each occurrence
toggles its answer. Even repetitions cancel but still require a valid target.
Only the final header receives a focus request. Use individual
<code>activate</code> calls when intermediate focus events matter.</p>
<p>Unsupported scenes, stale mounts, invalid IDs, unavailable controls and
pending pointer presses or clicks return false before any batch writes.
A true result commits both properties before focus. There is no subsequent
cancellation or replay. Effects of caller getters and focus handlers, including
redirects or nested commands, remain in effect. Read pending properties with
<code>getProp</code> and inspect the mirror after the frame if still mounted.
<a href="../performance/#accordion-batch">Compare eight toggles</a></p>
<h3 id="tab-actions">Navigate a tab group</h3>
<p>Tab enters the selected tab and leaves the group on the next press.
Left and Right wrap. Home and End activate the endpoints. Each button
names its own panel through <code>aria-controls</code>. Read stable IDs
from <code>data-gpui-id</code> within the mounted instance.</p>
<pre><code>// Use a tab ID from the current instance
instance.select(id);
instance.stepNow(performance.now());
const active = instance.inspect(id)?.state.selected;</code></pre>
<p>Use <code>focus(id)</code> to move focus independently. Repeated selections
can share one paint. Inspection reads the last presented state.
<a href="../components/tabs/">Try the controls</a> · <a href="../performance/#tab-keys">View timings</a></p>
<h3 id="keyboard-order">Keep keyboard focus when controls move</h3>
<p>Use one focus ring per active group of up to 256 controls. Rebuild it in
keyboard order with stable, unique IDs. Skip disabled and hidden controls.</p>
<pre><code>gpui_focus_ring_begin_frame(&amp;ring);
for (uint32_t i = 0; i &lt; visible_count; ++i) {{
    gpui_status_t status = gpui_focus_ring_register(&amp;ring, visible_ids[i]);
    if (status != GPUI_OK) return status;
}}
uint64_t selected = gpui_focus_ring_current(&amp;ring);</code></pre>
<p>Initialize the ring once with <code>gpui_focus_ring_init</code>. If the previous ID is
missing, current returns zero. Next starts at the first entry and previous at
the last. The host applies its choice to the window after declaring the layer.
<a href="../performance/#focus-ring">See rebuild measurements</a>.</p>
<h3 id="modal-focus">Return keyboard focus after dismissal</h3>
<p>Save the active opener for each level. Declare the new layer before setting focus,
even if its button uses the same numeric ID. Replacement keeps the parent opener.
The raw window ID can belong to a covered layer. Read the published node’s
<code>focused</code> property for visible focus.</p>
<pre><code>// Once the final blocking frame has passed
gpui_window_agent_set_modal(win, parent_dialog_id);
gpui_window_set_focus(win, opener_enabled_and_mounted ? opener_id : GPUI_FOCUS_NONE);</code></pre>
<p>Respect explicit host focus changes, including blur. Clear caller-owned mirrors
when changing layers after emission. Honor the next-frame request on instant close.</p>
<h3>Browser controls</h3>
<pre><code>const node = instance.inspect("104");
if (node?.actions.includes("setChecked")) instance.setChecked(node.id, true);</code></pre>
<p>Browser controls expose their own <code>data-gpui-id</code>, state and supported actions. Use decimal strings. Inspection includes bounds and a center pixel that may include text. The portable adapter also routes text, scrolling and dragging when the host implements them. See docs/HANDOFF.md in the source tree for platform coverage.</p>
<p>For a visible inventory cell, call <code>instance.inspectTableCell(0, "status")</code>
after paint. See the <a href="../components/data-table/#cell-inspection">DataTable example</a>.</p>
<h2>Fixed storage for up to 512 IDs</h2>
<p><a class="btn-ghost" href="id_index.h" download>Download id_index.h</a>
<a class="btn-ghost" href="id_index.c" download>Example</a>
<a class="btn-ghost" href="LICENSE" download>Apache 2.0</a></p>
<h2>One header, no runtime dependencies</h2>
<p>Assign a persistent 32-bit domain and local key. Keep the same pair across platforms. An ID is a lookup key, never authorization. Use decimal strings when passing 64-bit IDs through JSON.</p>
<pre><code>{html.escape(example)}</code></pre>
<p>Save both files in a directory and compile with <code>cc -std=c99 -O2 id_index.c -o lookup</code>. The index returns insertion positions. Store your own records in that order. Duplicate and full errors are negative. Reset invalidates all positions.</p>
<h2>Lookup and construction</h2>
{agent_table}
<p>Eight paired rounds on one AMD EPYC 9V74 CPU thread, GCC 14.2 release build. Each sample queries 65,536 shuffled IDs, including 8,192 misses. Odd IDs hit, adjacent even IDs miss. Scan and window order alternates. Median lookup excludes paint, indexing, IPC and OS accessibility delivery. The standalone header returns a position. The window API returns a node. Rebuild measures reset, insertion of all keys and one verification query, averaged over 1,024 builds per sample.</p>
<p>Run <code>bench_agent</code> from the release build. <a href="agent-index.json" download>Download measurements</a>. A scan can cost less for a single query. Expected constant-time lookup depends on key distribution. Clustered keys can take linear time.</p>
<h2>Follow a native window</h2>
<pre><code>gpui_agent_snapshot_t view;
if (gpui_window_agent_snapshot(win, &amp;view) == GPUI_OK) {{
    const gpui_a11y_node_t *node = gpui_window_agent_find(win, 104);
    if (node) inspect(node-&gt;label, node-&gt;checked);
}}</code></pre>
<p>Read on the UI thread. Skip a revision you already hold. If your previous revision matches <code>view.previous_revision</code>, remove <code>removed_ids</code>, apply <code>changed_indices</code> by position and resize to <code>count</code>. Otherwise copy the complete view. Borrowed pointers expire at the next reserve, render or teardown.</p>
<p>Built-in controls publish automatically. Call <code>gpui_window_agent_emit</code> during paint for custom nodes. Use stable IDs and public labels. The top 2³² IDs are reserved for anonymous parts whose positions may change. A modal hides earlier controls. Duplicate IDs or overflow make that frame unavailable.</p>
<p>The standalone index occupies {result["index_bytes"]:,} bytes here. Native windows start with two 32-node buffers. They grow automatically. Call gpui_window_agent_reserve before painting to avoid growth during a frame.</p>
<h2>Platform scope</h2>
<p>Desktop applications can query the C API in-process. Android dashboard controls use virtual accessibility nodes. The iOS dashboard uses identifiers such as <code>gpui.dashboard.104</code>. In the <a data-gpui-id="agent-ios-account" href="../platforms/ios/#account">UIKit account sample</a>, activate email, password or submit with <code>gpui.account.8301</code>, <code>gpui.account.8302</code> or <code>gpui.account.8303</code>. Simulator checks cover account callbacks. Android JNI tests use a simulated surface. Physical devices and assistive technology remain unverified.</p>
"""
    write_file(os.path.join(agent_dir, "index.html"), page_shell("Native ID Index", "Reusable C and C++ ID lookup and native window metadata", "agent-id/", base_path, components, rev, version, agent_body, {}))
    all_urls.append(f"https://olgunozoktas.github.io{base_path}agent-id/")
    with open(os.path.join(out_dir, "llms.txt"), "a", encoding="utf-8") as f:
        f.write("\nAccordion batchActions and final focus: agent-id/#accordion-batch\n")
        f.write("\nNative IDs and snapshot API: agent-id/ (headers: agent-id/id_map.h and agent-id/id_index.h)\n")

    # 1. Home & Quickstart
    matrix_rows = []
    for c in components:
        matrix_rows.append(
            f'<tr><td><a href="./{c["route"]}">{html.escape(c["name"])}</a></td>'
            f'<td>{html.escape(c["category"])}</td>'
            f'<td>{html.escape(c["platforms"]["native"])}</td>'
            f'<td>{html.escape(c["platforms"]["web_scalar"])}</td>'
            f'<td>{html.escape(c["platforms"]["web_simd128"])}</td></tr>'
        )
    home_body = f"""
<article class="guide">
<h1>Get started with GPUI-C</h1>
<p class="lead">Build native interfaces in C23 or render a scene in a browser with WebAssembly. Start with a headless dashboard or <a href="#web">try the web example</a>.</p>

<h2 id="install">Install on Linux</h2>
<p>Use GCC 14 or newer, CMake 3.25+, Ninja and Python 3.10+. These commands build the library and install it under <code>build/local</code>.</p>
<div class="code-head">
  <span>Terminal</span>
  <button type="button" class="btn-ghost" data-copy-target="qs-cmd">Copy commands</button>
</div>
<pre id="qs-cmd"><code>git clone https://github.com/olgunozoktas/gpui-c.git
cd gpui-c
cmake --preset release
cmake --build --preset release --parallel
cmake --install build/release --prefix "$PWD/build/local"</code></pre>

<h2 id="native">Render a native dashboard</h2>
<p>Run the example from the repository root. It draws a single frame to <code>dashboard.png</code> without opening a window.</p>
<pre><code>./build/release/dashboard_app dashboard.png</code></pre>
<p>See <code>examples/dashboard_app.c</code> for the full implementation or follow the <a href="./api/#native-api">C API example</a> to render your first control.</p>

<h2 id="web">Run a WebAssembly scene</h2>
<p>This canvas runs GPUI-C in your browser. <a href="./showcase/">Explore all six scenes</a> or <a href="./api/#web-abi">mount one in your own page</a>.</p>
<section class="demo-card" aria-label="WebAssembly example">
  <div class="demo-toolbar">
    <span id="demo-status" class="demo-status" role="status">Loading WebAssembly…</span>
  </div>
  <div class="canvas-frame">
    <canvas id="gpui-demo-canvas" class="gpui-canvas" width="800" height="460" tabindex="0" aria-label="GPUI-C interactive showcase canvas"></canvas>
    <div id="demo-error" class="canvas-error" hidden></div>
  </div>
  <details>
    <summary>Frame statistics</summary>
    <div id="demo-telemetry" class="telemetry-bar">Waiting for the first frame…</div>
  </details>
</section>

<h2 id="platforms">Platform support</h2>
{platforms.links("./")}
<p>For desktop and mobile applications, GPUI-C provides native C controls and platform
backends. Linux X11 and Wayland have run in virtual displays. Windows x64 input has run under Wine. Native Windows execution, macOS AppKit, Android and iOS device tests remain open.</p>
<p>The <a href="./ui/">standalone UI Kit</a> provides HTML, CSS and JavaScript modules.
Native controls and browser examples have separate coverage. Test input, accessibility,
fonts and layout on your target device.</p>
<p>Check the <a href="./api/#targets">build and test status by operating system</a> before choosing a target. See <a href="./performance/">performance benchmarks</a> for rendering times, memory use and test conditions.</p>
<details>
  <summary>Compare {len(components)} components</summary>
  <div class="scroll-table"><table class="data-tbl">
    <thead><tr><th>Component</th><th>Category</th><th>Native</th><th>Web scalar</th><th>Web SIMD128</th></tr></thead>
    <tbody>{"".join(matrix_rows)}</tbody>
  </table></div>
</details>
</article>
"""
    write_file(
        os.path.join(out_dir, "index.html"),
        page_shell("Get started", "GPUI-C ISO C23 native and WebAssembly GUI framework documentation", "", base_path, components, rev, version, home_body, {"scene_id": 0, "width": 800, "height": 460}),
    )

    # 2. 6-Scene Showcase Page
    from showcase import showcase_header
    showcase_body = showcase_header() + """
  <div class="canvas-frame">
    <canvas id="gpui-demo-canvas" class="gpui-canvas" width="800" height="500" tabindex="0" aria-label="GPUI-C 6-scene interactive canvas"></canvas>
    <div id="demo-error" class="canvas-error" hidden></div>
  </div>
  <details><summary data-gpui-id="scene-details">Frame details and accessible controls</summary>
  <div id="demo-telemetry" class="telemetry-bar">Waiting for first WASM frame...</div>
  <div class="a11y-mirror">
    <strong>Accessible controls</strong>
    <div id="a11y-mirror-nodes" class="a11y-mirror-nodes" aria-live="polite"></div>
  </div>
  </details>
</section>

<h2>Compare dashboard frames</h2>
<p>Runs the exact same 40-frame Animated Dashboard script (<code>examples/animated_dashboard_scene.c</code>) inside browser WASM. Final geometry (<code>sidebar_w</code>, <code>bar0</code>) and idle-skip invariants match native builds within tolerance, while <code>fb_hash</code> is verified bit-exact between Scalar and SIMD128 WASM (native uses FreeType/HarfBuzz whereas freestanding WASM uses the embedded 5&times;7 glyph atlas).</p>
<p><button type="button" class="btn-primary" id="btn-run-parity" disabled data-gpui-id="showcase-parity">Run 40-Frame Parity Trace</button></p>
<pre id="parity-output" aria-live="polite">Click "Run 40-Frame Parity Trace" to execute inside WASM.</pre>
"""
    write_file(
        os.path.join(out_dir, "showcase", "index.html"),
        page_shell("6 Interactive Scenes", "Six live C-rendered GPUI-C WebAssembly application scenes", "showcase/", base_path, components, rev, version, showcase_body, {"scene_id": 0, "width": 800, "height": 500}),
    )
    all_urls.append(f"https://olgunozoktas.github.io{base_path}showcase/")

    for name in ("scenes.js", "scenes.css"):
        shutil.copyfile(Path(root) / "docs/showcase" / name, Path(out_dir) / "showcase" / name)

    # 3. Dedicated GSAP-C Animation Lab
    gsap_comp = next(c for c in components if c["id"] == "gsap-adapter")
    anim_body = render_component_page(gsap_comp, None, None, "../")
    write_file(
        os.path.join(out_dir, "animation-lab", "index.html"),
        page_shell("GSAP-C Animation Lab", "Interactive GSAP-C C23 adapter laboratory running in GPUI-C WASM", "animation-lab/", base_path, components, rev, version, anim_body, {"scene_id": 119, "width": 760, "height": 260}),
    )
    all_urls.append(f"https://olgunozoktas.github.io{base_path}animation-lab/")

    # 4. Performance Lab
    with open(os.path.join(root, "reports", "benchmarks", "upstream.json"), encoding="utf-8") as f:
        direct = json.load(f)
    write_file(os.path.join(out_dir, "performance", "upstream.json"), json.dumps(direct, indent=2) + "\n")
    workloads = {
        "open": ("Open a 50K-row log", "Create, scroll and release"),
        "wheel": ("Scroll down and back", "512 wheel movements"),
        "jump": ("Jump through the log", "512 long scrolls"),
        "restore": ("Restore saved positions", "512 row anchors"),
        "hover": ("Editor hover", "706 targets · 16 pointer moves"),
        "scene": ("Dashboard scene", "12 charts · 769 quads"),
    }
    with open(os.path.join(root, "reports", "benchmarks", "desktop.json"), encoding="utf-8") as f:
        desktop = json.load(f)
    write_file(os.path.join(out_dir, "performance", "desktop.json"), json.dumps(desktop, indent=2) + "\n")
    cases = {
        "pass": ("Render pass", "Driver timestamps · no readback"),
        "vulkan": ("Vulkan offscreen", "96 bars · C Vulkan vs GPUI wgpu"),
        "simd": ("Software offscreen", "Same output · C SIMD vs GPUI wgpu"),
        "map": ("Window mapped", "Open call to X11 map event"),
        "paint": ("First paint", "Open call to visible cyan center pixel"),
        "text_repeat": ("Repeated code", "64 copies of the same line"),
        "text_change": ("Changing code", "64 new lines per batch"),
        "text_scroll": ("Scrolling code", "63 lines reused · 1 new line"),
        "rows_50000": ("50K rows", "Additional anonymous resident memory"),
        "rows_500000": ("500K rows", "Additional anonymous resident memory"),
    }
    sections = {}
    perf_body = """
<figure class="wasm-plot" id="desktop">
  <figcaption><span>Linux desktop · Zed GPUI 0.3.0</span><strong>GPUI and GPUI-C by workload</strong></figcaption>
  <p>All 40 frames matched the SIMD output byte for byte.</p>
  <div class="plot-key">Median per workload · Time in ms or µs · Memory in KiB</div>
  <div class="trace-grid">
"""
    for key, (title, note) in cases.items():
        row = desktop["summary"][key]
        longest = max(row["rust"], row["c"])
        perf_body += f'<div class="plot-group"><div class="plot-name">{title}<b>{row["ratio"]:.2f}× GPUI / C</b></div><small>{note}</small>'
        for label, value in (("GPUI", row["rust"]), ("GPUI-C", row["c"])):
            formatted = f"{value:.0f} KiB" if row["unit"] == "KiB" else (
                f"{value/1000:.3f} ms" if longest >= 1000 else f"{value:.3f} µs")
            perf_body += f'<div class="plot-row"><span>{label}</span><svg aria-hidden="true" width="100%" height="10"><rect width="{100*value/longest:.3f}%" height="10" rx="3"/></svg><span>{formatted}</span></div>'
        perf_body += "</div>"
    widths = desktop["validation"]["widths_px"]
    perf_body += f"""
  </div>
  <details><summary>What counts as a finished frame?</summary>
    <p>The pass test uses Vulkan timestamp queries and GPUI’s take_gpu_stats on separate draws without readback. Offscreen timing starts after scene construction and includes readback to an owned 640 × 480 RGBA image. The optional C Vulkan path accepts opaque rectangles with integral bounds. GPUI uses its general headless renderer. Neither measures monitor refresh or editor FPS.</p>
    <p>An external X11 client observes three new windows per round. The first paint check samples one pixel at intervals of at least 100 µs. Initialization before the open call is excluded.</p>
  </details>
  <details><summary>Text, memory and raw measurements</summary>
    <p>Each batch shapes 3,392 glyphs in DejaVu Sans Mono at 16 px. Glyph ID checksums match. Batch widths in pixels were {widths["c"][0]:.2f} for GPUI-C and {widths["rust"][0]:.2f} for GPUI. The two engines handle spacing and caching independently.</p>
    <p>List memory measures the increase in anonymous RSS after 512 anchor checks. It excludes application startup and video memory.</p>
    <p>Values summarize {len(desktop["rounds"])} alternating rounds. Rendering and shaping use 32 timed samples after eight warmups. Each list size runs in a fresh process.</p>
  </details>
  <p><a href="desktop.json" download>Download desktop samples and validation data (JSON)</a></p>
</figure>
"""
    sections["desktop"] = perf_body
    perf_body = """
<figure class="wasm-plot" id="upstream">
  <figcaption><span>Direct comparison · Native CPU</span><strong>GPUI-C and Zed GPUI 0.3.0</strong></figcaption>
  <div class="plot-key">Median time per workload · Lower is faster · Each pair has its own scale</div>
  <div class="trace-grid">
"""
    for key, (title, note) in workloads.items():
        row = direct["summary"][key]
        longest = max(row["rust_us"], row["c_us"])
        perf_body += f'<div class="plot-group"><div class="plot-name">{title}<b>{row["ratio"]:.2f}× GPUI / C</b></div><small>{note}</small>'
        for label, us in (("GPUI", row["rust_us"]), ("GPUI-C", row["c_us"])):
            perf_body += f'<div class="plot-row"><span>{label}</span><svg aria-hidden="true" width="100%" height="10"><rect width="{100*us/longest:.3f}%" height="10" rx="3"/></svg><span>{us:.3f} µs</span></div>'
        perf_body += "</div>"
    rounds = len(direct["rounds_ns"])
    wins = sum(row["wins"] for row in direct["summary"].values())
    perf_body += f"""
  </div>
  <p>Both executables ran on one {html.escape(direct["cpu"])} thread. Across {rounds} rounds with alternating start order, GPUI-C had the lower median in {wins} of {rounds * len(workloads)} comparisons.</p>
  <details><summary>What the tests measure</summary>
    <p>The Rust binary links the published gpui crate with default window features disabled. ListState uses a SumTree. GPUI-C caches the stride for uniform 24 px rows until a height changes. Hover checks rectangle containment. Dashboard construction includes overlap tracking and sorting in GPUI, and insertion-order batching in GPUI-C.</p>
    <p>Checksums cover row positions, hit stacks and scene bounds. Timing excludes text shaping, GPU rendering, window presentation and event dispatch. These results do not measure Zed editor FPS.</p>
  </details>
  <details><summary>Reproduce and inspect the measurements</summary>
    <p>Run <code>python3 benchmarks/upstream/compare.py --rounds {rounds}</code> in the repository. Each round discards eight warmups, then times 32 samples per workload. Values above are medians of the round medians. GCC {html.escape(direct["gcc"])} and {html.escape(direct["rustc"].split(" (")[0])} both target the host CPU.</p>
    <p><a href="upstream.json" download>Download samples and checksums (JSON)</a></p>
  </details>
</figure>
"""
    with open(os.path.join(root, "reports", "benchmarks", "components.json"), encoding="utf-8") as f:
        ui = json.load(f)
    write_file(os.path.join(out_dir, "performance", "components.json"), json.dumps(ui) + "\n")
    shutil.copyfile(os.path.join(root, "reports/benchmarks/agent-dom.json"), os.path.join(out_dir, "performance/agent-dom.json"))
    sections["cpu"] = perf_body
    perf_body = patch_table + '<p><a href="../agent-id/#patch">Patch API and raw samples</a></p>'
    shutil.copyfile(os.path.join(root, "reports/benchmarks/forms.json"), os.path.join(out_dir, "performance/forms.json"))
    kit_metrics = """<h2 id="forms">Forms and date ranges</h2>
<p>Median synchronous time per operation across 20 blocks of 50 in headless Chromium 156.
Resubmitting an empty login form took 1.441 ms. Selecting a full month and clearing it took 1.445 ms.
Excludes deferred observers and presentation. <a href="forms.json">Raw blocks</a></p>"""
    list_report = os.path.join(root, "reports/benchmarks/list-actions.json")
    shutil.copyfile(list_report, os.path.join(out_dir, "performance/list-actions.json"))
    with open(list_report, encoding="utf-8") as src:
        variants = json.load(src)["variants"]
    perf_body += """<h2 id="list">Jumping within one million rows</h2>
<p>Chromium 156 on Linux · 128 jumps per API and build. Median / p95 in milliseconds, including synchronous drawing and DOM updates. Browser presentation is excluded.</p>
<div class="table-wrap"><table><thead><tr><th>GPUI-C API</th><th>Scalar</th><th>SIMD128</th></tr></thead><tbody>"""
    for method in ("scrollToRow", "setPropF32"):
        perf_body += f"<tr><td>{method}</td>"
        for variant in ("scalar", "simd128"):
            sample = variants[variant]["methods"][method]
            perf_body += f'<td>{sample["median_ms"]:.1f} / {sample["p95_ms"]:.1f}</td>'
        perf_body += "</tr>"
    perf_body += """</tbody></table></div><p><a href="../components/virtual-list/">Try the list</a> · <a href="list-actions.json">Raw timings and WASM hashes</a></p>"""
    perf_body += '<h2 id="native-control">Native control lookup</h2>' + agent_table
    perf_body += '<p>Median nanoseconds on one EPYC 9V74 core. Rebuild includes all keys. <a href="../agent-id/">Method and standalone header</a></p>'
    perf_body += """<h2 id="agent">Agent control updates</h2>
<p>Three unchanged checkboxes in Chromium 156 took 12.1 µs per synchronization with stable DOM nodes and 58.2 µs when rebuilt. Median of 12 alternating rounds of 500 updates. This isolates DOM work and excludes painting and presentation. <a href="agent-dom.json">Samples</a></p>
"""
    def table_report_data(name):
        path = Path(root) / "reports/benchmarks" / (name + ".json")
        shutil.copyfile(path, Path(out_dir) / "performance" / path.name)
        return json.loads(path.read_text())

    sections["desktop"] += performance_charts.win32_tabs(
        table_report_data("win32-history"), table_report_data("win32-pilot"), table_report_data("win32-paired"))
    perf_body += performance_charts.table_lookup(table_report_data("table-lookup"))
    sections["agents"] = perf_body
    perf_body = """<h2 id="components">Historical component redraws</h2>
<p>Published 8e01541 vs agent-enabled 1f6dd88, in microseconds per WASM redraw (lower is better). Scenes changed visually. Each number is the median of eight round medians with alternating order, four warmups and 16 timed pointer redraws per round. One AMD EPYC 9V74 thread, Node 24.22.3, 760 × 320, GSAP enabled. Timing covers gpui_web_step and excludes browser presentation. All new scalar and SIMD128 final hashes matched. The font and UI changes increased the respective raw modules from 203,646 to 261,145 and 211,918 to 269,011 bytes.</p>
<div class="scroll-table"><table class="data-tbl">
<thead><tr><th>Component</th><th>Old scalar</th><th>Old SIMD128</th><th>New scalar</th><th>New SIMD128</th></tr></thead><tbody>"""
    for cid, rows in ui["runs"].items():
        perf_body += f"<tr><td>{html.escape(cid)}</td>" + "".join(f'<td>{row["median_us"]:.0f}</td>' for row in rows) + "</tr>"
    perf_body += """</tbody></table></div>
<p><a href="components.json" download>Download samples, p95 and hashes (JSON)</a></p>"""
    pairs = Path(root) / "reports/benchmarks/dashboard-pairs.json"
    shutil.copyfile(pairs, Path(out_dir) / "performance/dashboard-pairs.json")
    opt18 = table_report_data("opt18-isolated")
    perf_body += scene_mount_report.chart(table_report_data("scene-mount"))
    perf_body += lifecycle_report.chart(table_report_data("dashboard-lifecycle"), opt18)
    perf_body += performance_charts.opt18(opt18)
    perf_body += performance_charts.dashboard_pairs(json.loads(pairs.read_text()))
    trial = Path(root) / "reports/benchmarks/dashboard-opt15-repeat.json"
    shutil.copyfile(trial, Path(out_dir) / "performance" / trial.name)
    perf_body += performance_charts.renderer_repeat(json.loads(trial.read_text()))
    clock_samples = Path(root) / "reports/benchmarks/seek-clock.json"
    shutil.copyfile(clock_samples, Path(out_dir) / "performance/seek-clock.json")
    perf_body += performance_charts.seek_clock(json.loads(clock_samples.read_text()))
    perf_body += performance_charts.inventory_profile(table_report_data("inventory-profile"),
                                                       table_report_data("inventory-repeat"))
    perf_body += performance_charts.table_scroll(table_report_data("table-scroll-first"),
                                                 table_report_data("table-scroll"))
    jumps = Path(root) / "reports/benchmarks/table-jumps.json"
    shutil.copyfile(jumps, Path(out_dir) / "performance/table-jumps.json")
    perf_body += performance_charts.table_jumps(json.loads(jumps.read_text()))
    cells_report = Path(root) / "reports/benchmarks/table-cells.json"
    shutil.copyfile(cells_report, Path(out_dir) / "performance/table-cells.json")
    perf_body += performance_charts.table_cells(json.loads(cells_report.read_text()))
    table_report = Path(root) / "reports/benchmarks/table-seek.json"
    shutil.copyfile(table_report, Path(out_dir) / "performance/table-seek.json")
    perf_body += performance_charts.table_seek(json.loads(table_report.read_text()))
    scenes = Path(root) / "reports/benchmarks/showcase.json"
    shutil.copyfile(scenes, Path(out_dir) / "performance/showcase.json")
    perf_body += performance_charts.showcase(json.loads(scenes.read_text()))
    scripts_report = Path(root) / "reports/benchmarks/docs-scripts.json"
    shutil.copyfile(scripts_report, Path(out_dir) / "performance/docs-scripts.json")
    theme_report = Path(root) / "reports/benchmarks/theme-scripts.json"
    shutil.copyfile(theme_report, Path(out_dir) / "performance/theme-scripts.json")
    perf_body += performance_charts.docs_scripts(json.loads(scripts_report.read_text()),
                                                 json.loads(theme_report.read_text()))
    perf_body += performance_charts.report_updates(table_report_data("report-updates"))
    perf_body += performance_charts.docs_search(table_report_data("docs-search-layout"), table_report_data("docs-search"))
    perf_body += performance_charts.core_drawer(table_report_data("core-drawer"))
    perf_body += performance_charts.catalog_startup(table_report_data("catalog-startup"))
    perf_body += performance_charts.guide_startup(table_report_data("guide-startup"))
    perf_body += wide_redraw_report.chart(table_report_data("wide-opt19"), table_report_data("wide-direct"))
    perf_body += wide_redraw_report.repeat_chart(table_report_data("wide-repeat"))
    perf_body += performance_charts.catalog_restore(table_report_data("catalog-restore"))
    perf_body += performance_charts.viewer_wait(table_report_data("viewer-wait"))
    perf_body += performance_charts.viewer_pairs(
        table_report_data("viewer-pairs"), table_report_data("viewer-pilot"), table_report_data("viewer-factors"))
    table_report_data("theme-restore")  # Preserve the published #141 sample URL.
    perf_body += performance_charts.theme_paths(table_report_data("theme-paths"))
    perf_body += performance_charts.theme_restore(table_report_data("theme-history"), history=True)
    perf_body += performance_charts.theme_restore(table_report_data("theme-reconcile"))
    perf_body += performance_charts.report_finder(table_report_data("report-finder"))
    perf_body += performance_charts.report_combo(table_report_data("report-combo"))
    perf_body += performance_charts.report_share(table_report_data("report-share"))
    table_report_data("saved-share")
    perf_body += performance_charts.saved_reports(table_report_data("saved-reports"))
    perf_body += performance_charts.saved_edits(table_report_data("saved-edits"), table_report_data("saved-edits-164"))
    perf_body += performance_charts.saved_open(table_report_data("saved-open"),
                                               table_report_data("saved-profile-before"),
                                               table_report_data("saved-profile-after"),
                                               table_report_data("saved-open-scan"),
                                               table_report_data("saved-open-edits"))
    table_report_data("saved-profile-scan")
    perf_body += performance_charts.saved_thread(
        table_report_data("saved-long"), table_report_data("saved-wall"),
        table_report_data("saved-thread"), table_report_data("saved-guard-edits"))
    perf_body += performance_charts.saved_identity(table_report_data("saved-identity"))
    perf_body += tile_report(root)
    perf_body += idle_report(root)
    perf_body += uniform_report(root)
    perf_body += release_report(root)
    perf_body += dashboard_report(root)
    perf_body += wasm_mount_report(root)
    interner_trials = []
    for suffix in ("", "-plain", "-cpu"):
        with open(os.path.join(root, f"reports/benchmarks/interner{suffix}.json"), encoding="utf-8") as src:
            interner_trials.append(json.load(src))
    perf_body += interner_report(*interner_trials)
    with open(os.path.join(root, "reports/benchmarks/arena.json"), encoding="utf-8") as src:
        arena_data = json.load(src)
    with open(os.path.join(root, "reports/benchmarks/arena-eight.json"), encoding="utf-8") as src:
        perf_body += arena_report(arena_data, json.load(src))
    with open(os.path.join(root, "reports/benchmarks/gsap-cache.json"), encoding="utf-8") as src:
        perf_body += cache_report(json.load(src))
    with open(os.path.join(root, "reports/benchmarks/gsap-pair.json"), encoding="utf-8") as src:
        perf_body += gsap_report(json.load(src))
    for file in ("tile-rows.json", "dashboard-idle.json", "release88-web.json", "release88-plain.json", "release88-cycles.json", "release88-profile.json",
                 "uniform-native.json", "uniform-web.json", "uniform-plain.json", "uniform-cycles.json",
                 "uniform-profile.json", "dashboard-control.json", "dashboard-change.json", "dashboard-same.json",
                 "dashboard-paired.json", "dashboard-profile.json", "dashboard-heap.json",
                 "mount-before.json", "mount-after.json", "mount-timing.json", "mount-repeat.json",
                 "interner.json", "interner-isolated.json", "interner-plain.json", "interner-cpu.json",
                 "arena.json", "arena-eight.json", "gsap-cache.json", "gsap-pair.json", "redraw-gsap.json", "redraw-plain.json", "redraw-controls.json",
                 "control-pixels.json", "control-contrast.txt"):
        shutil.copyfile(os.path.join(root, "reports", "benchmarks", file),
                        os.path.join(out_dir, "performance", file))
    with open(os.path.join(root, "reports/benchmarks/redraw-controls.json"), encoding="utf-8") as src:
        focused = json.load(src)
    perf_body += """<h2 id="contrast">Control contrast and redraw time</h2>
<p>8431de7 → ea00771. We sampled opaque interior pixels in Chromium using scalar and SIMD128 WebAssembly.
In dark mode, slider and progress fill against track rose from 2.23:1 to 3.27:1.
The idle off-switch rose from 2.94:1 to 6.42:1. Light rail contrast dropped from 4.50:1 to 3.17:1
to make the empty track visible on light backgrounds. Native tests also check hover, press and elevated surfaces.</p>
<p><a href="control-pixels.json">Browser pixels</a> · <a href="control-contrast.txt">Native measurements</a></p>
<p>Median microseconds per redraw on one AMD EPYC 9V74 thread with GSAP enabled.
40 alternating rounds of 16 pointer updates per module, after four warmups per round.
These timings cover the WASM step and exclude browser presentation.</p>
<div class="scroll-table"><table class="data-tbl">
<thead><tr><th>Component</th><th>Old scalar</th><th>Old SIMD128</th><th>New scalar</th><th>New SIMD128</th></tr></thead><tbody>"""
    for cid, rows in focused["runs"].items():
        perf_body += f"<tr><td>{html.escape(cid)}</td>" + "".join(f'<td>{row["median_us"]:.1f}</td>' for row in rows) + "</tr>"
    perf_body += """</tbody></table></div>
<p><a href="redraw-controls.json">40-round raw samples</a> · All 20 scenes, eight rounds
<a href="redraw-gsap.json">with GSAP</a> and <a href="redraw-plain.json">without GSAP</a>.
In the longer run the scalar switch was slower, while SIMD128 switch medians were almost equal.
The shorter run gave a different ordering. Timing varied and does not establish an overall speedup.
Scalar and SIMD128 within each revision agreed on every sampled final 32-bit framebuffer hash.
The switch, slider, progress and theme examples changed pixels across revisions.</p>
"""
    for filename in ("kit-cache.json","account-alerts.json","task-pages.json","tasks.json","tasks-early.json","project-jump.json","project-pages.json","projects.json","account-edit.json","account-submit.json","agent-refresh.json","agent-refresh-visible.json","form-reset.json","account-visibility.json","account-scale.json","gallery-startup.json","pointer-trace.json","pointer-forced.json","app-shell.json","settings.json","invitations.json","invitation-roles.json","inbox.json","inbox-cursor.json","inbox-source.json","inbox-binding.json","inbox-layout.json","inbox-inspect.json","workspace-inspect.json","task-setup.json","task-add.json","form-inspect.json","account-inspect.json","invitation-rows.json","invitation-edits.json","invitation-preview.json","invitation-visible.json","form-errors.json","kit-registry.json","platform-registry.json","agent-x11.json","agent-x11-modal.json","x11-stages.json","x11-motion.json","x11-motion-controls.json","agent-focus.json","focus-ring.json","tab-keys.json","accordion-keys-before.json","accordion-keys.json","dialog-keys.json","accordion-visible.json","dialog-stages.json","accordion-events.json","dialog-matrix.json","accordion-batch.json","dialog-cpu.json","dialog-repeat.json","accordion-matrix.json","accordion-merged.json","accordion-repeat.json","combobox.json","combobox-mount.json","directory.json","directory-pair.json"):
        shutil.copyfile(os.path.join(root, "reports/benchmarks", filename),
                        os.path.join(out_dir, "performance", filename))
    with open(os.path.join(root, "reports/benchmarks/pointer-trace.json"), encoding="utf-8") as src:
        pointer = json.load(src)
    with open(os.path.join(root, "reports/benchmarks/account-edit.json"), encoding="utf-8") as src:
        edits = json.load(src)
    kit_cache_report = Path(root) / "reports/benchmarks/kit-cache.json"
    kit_metrics += performance_charts.kit_cache(json.loads(kit_cache_report.read_text()))
    alert_report = Path(root) / "reports/benchmarks/account-alerts.json"
    kit_metrics += performance_charts.account_alerts(json.loads(alert_report.read_text()))
    kit_metrics += """<h2 id="account-edit">Editing an email without changing form status</h2>
<p>Replace a nonempty email with another while the form stays idle or the same
validation error remains visible. The previous implementation rewrote the form
and submit button on every edit. The new handler keeps the existing controls
and updates individual errors when needed.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr>
<th>Form</th><th>Status</th><th>Before p50 / p95 µs</th>
<th>After p50 / p95 µs</th><th>DOM mutations per edit</th></tr></thead><tbody>"""
    for case in edits["cases"]:
        label = "Sign in" if case["mode"] == "login" else "Recovery"
        kit_metrics += f'<tr><td>{label}</td><td>{html.escape(case["status"])}</td>'
        for key in ("baseline", "candidate"):
            row = case[key]
            kit_metrics += f'<td>{row["medianUs"]:.1f} / {row["p95Us"]:.1f}</td>'
        kit_metrics += (f'<td>{case["baseline"]["mutations"]} → '
                      f'{case["candidate"]["mutations"]}</td></tr>')
    kit_metrics += """</tbody></table></div>
<p>Three Chromium 156 runs on Linux. Each case includes 60 paired blocks of 100
synthetic input events with immediate agent checks and a microtask yield.
Times are per edit within a block. Hidden forms exclude rendering and physical
keyboard latency. Mutations were counted separately.
<a href="account-edit.json">Samples and module hashes</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/account-submit.json"), encoding="utf-8") as src:
        submits = json.load(src)
    kit_metrics += """<h2 id="account-submit">Account submission with cancellation support</h2>
<p>Each <a href="../ui/account.html">account form</a> passes an AbortSignal to the host.
Switching views or destroying a pending form signals cancellation. The host must
forward the signal to its request. These measurements cover successful local callbacks.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Form</th>
<th>Before (µs)</th><th>With cancellation (µs)</th></tr></thead><tbody>"""
    for case in submits["cases"]:
        label = "Sign in" if case["mode"] == "login" else "Recovery"
        medians = case["median_us"]
        kit_metrics += (f'<tr><td>{label}</td><td>{medians["baseline"]:.1f}</td>'
                        f'<td>{medians["account"]:.1f}</td></tr>')
    kit_metrics += """</tbody></table></div>
<p>Median time per submission across 72 paired blocks of 25 submissions in three Chromium 156
launches. Includes validation, a resolved promise, state checks and field clearing.
Hidden forms exclude rendering, network activity and real authentication.
<a href="account-submit.json">Raw samples and module hashes</a></p>"""
    kit_metrics += """<h2 id="agent-refresh">Updating account controls once</h2>
<p>The account form now shares the layout’s agent binding. A full refresh consumes earlier queued
changes before scanning the controls. Cancellation support is enabled in both versions.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Form</th><th>Layout</th>
<th>Before (µs)</th><th>After (µs)</th></tr></thead><tbody>"""
    for filename, layout in (("agent-refresh-visible.json", "Forced"), ("agent-refresh.json", "Hidden")):
        with open(os.path.join(root, "reports/benchmarks", filename), encoding="utf-8") as src:
            for case in json.load(src)["cases"]:
                label = "Sign in" if case["mode"] == "login" else "Recovery"
                medians = case["median_us"]
                kit_metrics += (f'<tr><td>{label}</td><td>{layout}</td>'
                                f'<td>{medians["baseline"]:.1f}</td><td>{medians["account"]:.1f}</td></tr>')
    kit_metrics += """</tbody></table></div>
<p>Median block average across three Chromium 156 launches, 24 paired blocks per launch,
25 successful local submissions per block. Forced layout reads the pending and success heights
at 1280 × 900. Hidden forms isolate scripting. Separate instrumentation counted 34 → 10
control aria-busy reads for sign-in and 20 → 6 for recovery. No server or screen presentation.
<a href="agent-refresh-visible.json">Forced layout samples</a> ·
<a href="agent-refresh.json">Hidden samples</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/kit-registry.json"), encoding="utf-8") as src:
        discovery = json.load(src)
    old = discovery["format"]["filesAndGroups"]
    new = discovery["format"]["withAgents"]
    kit_metrics += f"""<h2 id="kit-registry">Agent registry size</h2>
<p>The first version of <a href="../ui/src/registry.json">agent discovery</a> covers
{discovery["groups"]} portable groups and {discovery["views"]} views. With the same file hashes,
the registry grew from {old["bytes"]:,} to {new["bytes"]:,} bytes. Local gzip level 9
added {new["gzip9"] - old["gzip9"]:,} bytes. Individual example downloads exclude the registry.
This measures file size only. <a href="kit-registry.json">Measurements and digest</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/directory-pair.json"), encoding="utf-8") as src:
        kit_metrics += directory_pair_report(json.load(src))
    with open(os.path.join(root, "reports/benchmarks/directory.json"), encoding="utf-8") as src:
        kit_metrics += directory_report(json.load(src))
    with open(os.path.join(root, "reports/benchmarks/combobox-mount.json"), encoding="utf-8") as src:
        kit_metrics += mount_report(json.load(src))
    with open(os.path.join(root, "reports/benchmarks/combobox.json"), encoding="utf-8") as src:
        picker = json.load(src)
    kit_metrics += f"""<h2 id="combobox">Search across 100,000 options</h2>
<p>Only eight options appear in the DOM at a time. A new search scans the list.
Extending a query checks only the previous matches. Both paths below select the
same last city. The second path starts with ten matches and excludes the cost
of typing the prefix.</p>
<figure class="wasm-plot"><figcaption>Final edit through layout · median at 100,000 options</figcaption>"""
    comparisons = [(r["width"], r["metrics"]) for r in picker["summary"] if r["size"] == 100000]
    longest = max(m[k]["median"] for _, m in comparisons for k in ("cold.layout","narrow.layout"))
    for width, timings in comparisons:
        kit_metrics += f'<div><strong>{width} px</strong>'
        for label, k in (("Full list","cold.layout"),("Prefix","narrow.layout")):
            t = timings[k]["median"]
            kit_metrics += f'<div class="plot-row"><span>{label}</span><svg aria-hidden="true" width="100%" height="10"><rect width="{100*t/max(longest,1):.3f}%" height="10" rx="3"/></svg><span>{t/1000:.2f} ms</span></div>'
        kit_metrics += '</div>'
    kit_metrics += """</figure><div class="scroll-table"><table class="data-tbl">
<caption>Median times in ms and estimated extra heap after mount</caption>
<thead><tr><th>Width</th><th>Options</th><th>Mount</th><th>All match</th><th>Full list</th>
<th>Prefix</th><th>No match</th><th>↓</th><th>End</th><th>MiB</th></tr></thead><tbody>"""
    for row in picker["summary"]:
        kit_metrics += f'<tr><td>{row["width"]} px</td><td>{row["size"]:,}</td>'
        for k in ("mount","common.layout","cold.layout","narrow.layout","miss.layout","arrow.layout","last.layout"):
            kit_metrics += f'<td>{row["metrics"][k]["median"]/1000:.2f}</td>'
        kit_metrics += f'<td>{row["mountedBytes"]/1048576:.2f}</td></tr>'
    kit_metrics += f"""</tbody></table></div>
<p>Three Chromium sessions, eight samples per session after two warmups.
Mount excludes generating options. Edits and keyboard events include forced layout.
The raw frame samples end at the next animation callback, before any guarantee of
display. Heap deltas include backing storage after forced collection with the source
list retained. They exclude process memory outside the JS heap and its backing stores.</p>
<p><a href="../ui/combobox.html">Try the picker</a> ·
<a href="../ui/combobox.zip">Download example ({picker["zipBytes"]:,} bytes)</a> ·
<a href="combobox.json">Raw trials, p95 and file sizes</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/accordion-repeat.json"), encoding="utf-8") as src:
        kit_metrics += merged_report(json.load(src))
    with open(os.path.join(root, "reports/benchmarks/accordion-merged.json"), encoding="utf-8") as src:
        kit_metrics += accordion_report(json.load(src))
    with open(os.path.join(root, "reports/benchmarks/dialog-cpu.json"), encoding="utf-8") as src:
        cpu = json.load(src)
    with open(os.path.join(root, "reports/benchmarks/dialog-repeat.json"), encoding="utf-8") as src:
        repeat = json.load(src)
    kit_metrics += """<h2 id="dialog-cpu">Dialog layout and CPU time</h2>
<p>The overlay now reads the scroll position alongside the canvas bounds
before changing the document. Four open and cancel pairs run synchronously
in each sample. Each experiment uses eight Chromium sessions and
96 uninstrumented SIMD128 samples per build and width.</p>
<p>The initial experiment measured each build in a separate block.
The repeat alternated short blocks with tracing disabled throughout.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Width</th>
<th>Experiment</th><th>Statistic</th><th>622d604</th><th>Early scroll read</th><th>Change · 95% interval</th>
</tr></thead><tbody>"""
    for experiment,data in (("Initial",cpu),("Repeat",repeat)):
        for row in data["plain"]:
            kit_metrics += f"""<tr><td>{row['width']} px</td><td>{experiment}</td><td>{row['metric']}</td>
<td>{row['base']/1000:.2f} ms</td><td>{row['candidate']/1000:.2f} ms</td>
<td>{row['delta']/1000:+.2f} ms [{row['low']/1000:+.2f}, {row['high']/1000:+.2f}]</td></tr>"""
    kit_metrics += """</tbody></table></div>
<p>Negative changes favor the update. An interval spanning zero leaves the
direction uncertain. Intervals resample matched browser sessions.
The initial desktop slowdown did not repeat. All four repeat intervals
span zero. The evidence supports fewer layouts, with no consistent change
in overall latency.</p>
<h3>Inside the accessibility mirror</h3>
<p>Separate traces count layout events during eight mirror updates. The last
two columns show the same slowest mirror sample per row. Renderer main
thread CPU time excludes time waiting or running work on other threads.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr>
<th>Width</th><th>Version</th><th>Median layouts</th><th>Median CPU</th>
<th>Max elapsed</th><th>CPU at max</th></tr></thead><tbody>"""
    for width in (390,1360):
        for site,label in (("base","622d604"),("candidate","Early read")):
            spans = [m for trial in cpu["trials"] if trial["trace"] and trial["site"]==site
                     and trial["width"]==width for m in trial["mirror"]]
            slow = max(spans,key=lambda m:m[0])
            kit_metrics += f"""<tr><td>{width} px</td><td>{label}</td>
<td>{median(m[3] for m in spans):g}</td><td>{median(m[1] for m in spans)/1000:.2f} ms</td>
<td>{slow[0]/1000:.2f} ms</td><td>{slow[1]/1000:.2f} ms</td></tr>"""
    kit_metrics += """</tbody></table></div>
<p>Tracing adds overhead. The elapsed and CPU gap alone cannot identify
the source of a stall. The JS adapter grew by 603 bytes. Both WASM files
are byte-identical to the previous build.
<a href="dialog-cpu.json">Timing samples and event counts</a> ·
<a href="dialog-repeat.json">Repeat samples</a> ·
<a href="../agent-id/#dialog-actions">Focus behavior</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/accordion-batch.json"), encoding="utf-8") as src:
        batches = json.load(src)
    kit_metrics += """<h2 id="accordion-batch">Eight Accordion toggles</h2>
<p>When only the last header needs focus, one <code>activateMany</code> call
cuts median time through synchronous paint by 20–57% versus eight calls in
the same build. The next animation callback still takes about 16–17 ms.
Ordinary calls preserve intermediate focus events. Their median through paint
rose in six of eight cases compared with 96f5f06.</p>
<p>Four fresh Chromium sessions, 48 samples per row and method. The 390 px
view uses scalar WASM and 1360 px uses SIMD128. Even counts restore both
answers. Odd counts change both. All times are medians in µs.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr>
<th>Width · pointer</th><th>Counts</th><th>Method</th><th>Dispatch</th>
<th>Through paint</th><th>Through next frame</th></tr></thead><tbody>"""
    for run in sorted(batches["runs"], key=lambda row: (row["width"],row["pointer"])):
        for case, counts in [("even","Even"),("changed","Odd")]:
            for method,label in [("base.ordinary","96f5f06 × 8"),("candidate.ordinary","Current × 8"),
                                 ("candidate.batch","Batch × 1")]:
                kit_metrics += f'<tr><td>{run["width"]} · {html.escape(run["pointer"])}</td><td>{counts}</td><td>{label}</td>'
                for stage in ("dispatch","sync","next"):
                    metric = run["metrics"][f"{method}.{case}.{stage}"]
                    kit_metrics += f'<td>{metric["median"]:,.1f}</td>'
                kit_metrics += "</tr>"
    kit_metrics += """</tbody></table></div>
<p>Each measured sequence produced one paint, matching final state and frame
hashes, and no extra paint on drain or idle. These shared-host measurements
include browser scheduling. They do not measure display latency.
<a href="accordion-batch.json">Samples, p95 and separate focus traces</a> ·
<a href="../agent-id/#accordion-batch">Command contract</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/dialog-matrix.json"), encoding="utf-8") as src:
        matrix = json.load(src)
    kit_metrics += """<h2 id="dialog-matrix">Dialog position at first focus</h2>
<p>Cancel and the restored opener now match their painted buttons when the browser
first announces focus. Both builds keep native modal behavior. Each sample measures
four open and cancel pairs with SIMD128 in headless Chromium.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr>
<th>Width</th><th>Timing</th><th>da6e8c3</th><th>Early positioning</th><th>p95 change · 95% interval</th>
</tr></thead><tbody>"""
    for row in matrix["summary"]:
        cells = row["metrics"]
        kit_metrics += f'<tr><th scope="row">{row["width"]} px</th><td>{html.escape(row["mode"])}</td>'
        for site_name in ("base","candidate"):
            cell = cells[site_name]
            kit_metrics += f'<td>{cell["median"]/1000:.2f} / {cell["p95"]/1000:.2f}</td>'
        effect = row["effects"]["p95"]["overlay"]
        kit_metrics += (f'<td>{effect["delta"]/1000:+.2f} '
                        f'[{effect["low"]/1000:+.2f}, {effect["high"]/1000:+.2f}]</td></tr>')
    kit_metrics += """</tbody></table></div>
<p>Median / p95 in ms. Plain runs time only the synchronous activation and refresh.
Traced runs also measure individual calls. Each build and width has 96 samples per mode
across eight fresh sessions. Negative changes favor the update. Intervals that include
zero leave the direction unresolved. These estimates are exploratory on a shared host.</p>
<p>With early positioning, both plain medians increased and both plain p95 estimates
decreased. Every interval for this release change spans zero. The measured improvement
is correct geometry during focus. A latency gain remains unconfirmed.</p>
<details><summary>Separate the earlier shadow renderer and browser changes</summary>
<p>For the earlier release, compare each renderer with each browser host. This isolates
the two changes from the new focus placement above. Each cell shows median / p95 in ms.
The renderer reduced the plain median by an estimated 3.62 ms at 1360 px and
3.40 ms at 390 px, averaging over both hosts. Its p95 effect remains uncertain.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Width / timing</th>
<th>Original</th><th>Renderer only</th><th>Host only</th><th>Both</th></tr></thead><tbody>"""
    for row in matrix["summary"]:
        kit_metrics += f'<tr><th scope="row">{row["width"]} · {html.escape(row["mode"])}</th>'
        for key in ("h0r0","h0r1","h1r0","h1r1"):
            cell = row["metrics"][key]
            kit_metrics += f'<td>{cell["median"]/1000:.2f} / {cell["p95"]/1000:.2f}</td>'
        kit_metrics += "</tr>"
    kit_metrics += """</tbody></table></div>
<p>Each randomly ordered session is followed by its reverse. Intervals resample
whole sessions with all builds paired. The raw report includes the host and renderer
contrasts and their interaction. Native show, close and focus are nested inside mirror
work. Timings exclude display latency. The updated JS host adds 1,217 bytes.
The WASM binaries are unchanged from da6e8c3.</p></details>
<p><a href="dialog-matrix.json">Timing samples and paired estimates</a> ·
<a href="../components/dialog/">Try the dialog</a></p>
<details data-gpui-scope="dialog-replay" class="matrix-replay"><summary data-gpui-id="dialog-replay-toggle">Replay the original comparison</summary>
<p>Use a checkout with the full source and Pages histories. These commands build
six local sites and check the two historical releases at 390 and 1360 px.</p>
<pre><code>work=$(mktemp -d)
python3 scripts/prepare_dialog_matrix.py "$work/dialog" --historical-pair
python3 scripts/bench_dialog_matrix.py "$work/dialog" --smoke
python3 scripts/test_shadow_parity.py "$work/dialog"</code></pre>
<p>The Chromium 156 replay matched all 84 scalar and 84 SIMD128 frames between
the releases. The short run checks behavior. The timing chart uses the original
eight sessions. Keep the experimental sites local.</p></details>"""
    with open(os.path.join(root, "reports/benchmarks/dialog-stages.json"), encoding="utf-8") as src:
        stages = json.load(src)["runs"]
    kit_metrics += """<h2 id="dialog-stages">Dialog rendering and focus costs</h2>
<p>How much of a confirmation is spent drawing, and how much is spent moving focus?
Compare the same visible controls in Chromium. The candidate blends flat shadow spans
together and reads page offsets only for the open modal.</p>
<p>Median / p95 in milliseconds. Each pair combines two passes per build in A, B, B, A order.
Each pass records 24 open and cancel pairs after eight warmups, followed by 32 bursts
of four pairs. Single totals include activation, synchronous refresh and a final layout
read. Burst times sum activation and refresh only. The mirror includes native modal work.
Overlay positioning includes the canvas geometry read. These nested times overlap.</p>"""
    for before, after in zip(stages[::2], stages[1::2], strict=True):
        if (before["site"], after["site"]) != ("base","candidate") or any(
                before[key] != after[key] for key in ("width","variant","hashes")):
            raise ValueError("Mismatched dialog configurations")
        kit_metrics += f'<h3>{after["width"]} px · {html.escape(after["variant"].upper())}</h3>'
        kit_metrics += """<div class="scroll-table"><table class="data-tbl"><thead><tr>
<th>Operation</th><th>2a469c9</th><th>Updated</th></tr></thead><tbody>"""
        for key, label in (("open.total","Open through layout"), ("cancel.total","Cancel through layout"),
                           ("burst","Four open and cancel pairs"), ("open.draw","Open · C frame"),
                           ("open.present","Open · canvas presentation"), ("open.mirror","Open · accessibility mirror"),
                           ("open.show","Open · showModal"), ("open.overlay","Open · position overlay"),
                           ("open.rect","Open · canvas geometry"), ("open.layout","Open · final layout read"),
                           ("cancel.draw","Cancel · C frame"), ("cancel.mirror","Cancel · mirror and focus"),
                           ("cancel.overlay","Cancel · position opener")):
            kit_metrics += f'<tr><th scope="row">{label}</th>'
            for run in (before, after):
                m = run["metrics"][key]
                kit_metrics += f'<td>{m["median"]/1000:.3f} / {m["p95"]/1000:.3f}</td>'
            kit_metrics += "</tr>"
        kit_metrics += "</tbody></table></div>"
    kit_metrics += """<p>These are synchronous browser calls on a shared host. Timing probes add
overhead. Results exclude input hardware and display latency. Each WASM package grew by
680 bytes. <a href="dialog-stages.json">Raw samples and trial counts</a> ·
<a href="../components/dialog/">Try the dialog</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/dialog-keys.json"), encoding="utf-8") as src:
        dialog_runs = json.load(src)["runs"]
    kit_metrics += """<h2 id="dialog-keys">Dialog focus and rendering · initial release</h2>
<p>How long does it take to open the confirmation and focus Cancel?
Each cell shows median and p95 in milliseconds. Dispatch and synchronous refresh
are measured separately in headless Chromium with the inspector closed.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Viewport / WASM</th>
<th>Open dispatch</th><th>Open refresh</th><th>Cancel dispatch</th><th>Cancel refresh</th>
<th>4 cycles</th><th>Idle paints / probes</th></tr></thead><tbody>"""
    for run in dialog_runs:
        kit_metrics += f'<tr><td>{run["width"]} px / {html.escape(run["variant"])}</td>'
        for key in ("openActivate", "openStepNow", "cancelActivate", "cancelStepNow", "burst"):
            metric = run["metrics"][key]
            kit_metrics += f'<td>{metric["median"]/1000:.3f} / {metric["p95"]/1000:.3f}</td>'
        kit_metrics += f'<td>{run["idlePaints"]} / {run["idleChecks"]}</td></tr>'
    kit_metrics += """</tbody></table></div>
<p>Each configuration runs 16 warmups, 96 measured open and cancel pairs and 24 bursts
of four pairs. Each transition checks browser and C focus. Times exclude display latency.
Widths differ, so these results cannot isolate SIMD gains.
<a href="dialog-keys.json">Raw samples</a> · <a href="../components/dialog/">Try the dialog</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/accordion-events.json"), encoding="utf-8") as src:
        events = json.load(src)["runs"]
    kit_metrics += """<h2 id="accordion-events">When a heading moves under the pointer</h2>
<p>Opening the first answer moves the second heading by 36 px. Even with the mouse
still, Chromium can send a canvas pointerleave as the heading slides under it.
The updated renderer checks whether either header actually changed hover state.</p>
<p>Each cell counts extra paints during the next animation frame / observed windows.
The mouse clicks alternate between visible headings. The pointer stays at the last
click for synthetic clicks and ID actions. The control repeats alternating ID actions
with the pointer parked away from the canvas. Warmups are included in paint counts.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr>
<th>Viewport · build</th><th>Mouse</th><th>Synthetic</th><th>ID action</th>
<th>8 actions</th><th>8 forced</th><th>Parked</th></tr></thead><tbody>"""
    for run in events:
        label = "c3fb490" if run["site"] == "base" else "Hover check"
        kit_metrics += f'<tr><td>{run["width"]} · {label}</td>'
        for mode in ("mouse","synthetic","agent","burst","forced","parked"):
            source = "parked" if mode == "parked" else "windows"
            rows = [w for t in run["trials"] for w in t[source] if w[0] == mode]
            kit_metrics += f'<td>{sum(w[4] for w in rows)} / {len(rows)}</td>'
        kit_metrics += "</tr>"
    kit_metrics += """</tbody></table></div>
<p>Median / p95 in milliseconds on a shared host. Two fresh Chromium sessions reverse
the order of the builds and the assignment of synthetic and ID actions to headings.
Each build has four passes at each width. Single actions include a layout read.
Burst timings end at the synchronous refresh. Event and hash probes add overhead.
These results exclude hardware input and display latency.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr>
<th>Viewport · WASM · build</th><th>Mouse handler through layout</th><th>ID through layout</th>
<th>8 actions</th><th>8 forced</th></tr></thead><tbody>"""
    for run in events:
        label = "c3fb490" if run["site"] == "base" else "Hover check"
        kit_metrics += f'<tr><td>{run["width"]} · {html.escape(run["variant"])} · {label}</td>'
        for key in ("mouse.total","agent.total","burst","forced"):
            m = run["metrics"][key]
            kit_metrics += f'<td>{m["median"]/1000:.3f} / {m["p95"]/1000:.3f}</td>'
        kit_metrics += "</tr>"
    kit_metrics += """</tbody></table></div>
<p>At each width, all 64 extra paints followed a canvas leave and produced the same
32-bit framebuffer hash as the preceding frame. The updated build received the same
64 leaves and drew no extra frames. Eight-action medians rose at both widths.
At 390 px the median rose 18.2% and p95 fell 20.3%. Those timings end before the
next animation frame. <a href="accordion-events.json">Event traces, hashes and timings</a> ·
<a href="../components/accordion/">Try the headings</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/accordion-visible.json"), encoding="utf-8") as src:
        visible = json.load(src)["runs"]
    kit_metrics += """<h2 id="accordion-visible">Accordion with visible controls</h2>
<p>Both builds show the same two focusable headings. The candidate updates only changed
property controls and moves the second heading when the first answer changes.</p>
<p>Median / p95 in microseconds. Each column combines two passes in an A, B, B, A sequence.
Each pass uses 8 warmups, 24 samples per input path and 12 eight-action bursts per mode.
A trusted Chromium mouse click transfers focus before the handler runs. Handler totals
include a synchronous refresh and a layout read. Pointer travel, prior focus transfer,
compositor and display time are excluded. Host sync includes property and overlay updates.
Focus time for synthetic clicks is part of dispatch.</p>"""
    for base, candidate in zip(visible[::2], visible[1::2], strict=True):
        if (base["site"], candidate["site"]) != ("base","candidate") or any(
                base[key] != candidate[key] for key in ("width","variant")):
            raise ValueError("Mismatched accordion configurations")
        kit_metrics += f'<h3>{base["width"]} px · {html.escape(base["variant"].upper())}</h3>'
        kit_metrics += """<div class="scroll-table"><table class="data-tbl"><thead><tr>
<th>Operation</th><th>e06e64a</th><th>Targeted updates</th></tr></thead><tbody>"""
        for key, label in (("mouse.downToFocus","Pointer down to focus event"),
                           ("mouse.dispatch","Mouse click handler"), ("mouse.c","C frame"),
                           ("mouse._present","Canvas presentation call"), ("mouse._syncA11y","Accessibility mirror"),
                           ("mouse.host","Host sync"), ("mouse.layout","Layout read"),
                           ("mouse.total","Mouse handler through layout"),
                           ("synthetic.focus","Synthetic focus call"), ("synthetic.dispatch","Synthetic dispatch"),
                           ("synthetic.total","Synthetic through layout"), ("agent.total","Agent through layout"),
                           ("burst","Eight actions, one refresh"), ("forced","Eight forced refreshes")):
            kit_metrics += f'<tr><th scope="row">{label}</th>'
            for run in (base, candidate):
                m = run["metrics"][key]
                kit_metrics += f'<td>{m["median"]:.1f} / {m["p95"]:.1f}</td>'
            kit_metrics += "</tr>"
        kit_metrics += "</tbody></table></div>"
    kit_metrics += """<p>Headless Chromium on a shared host. Compare within each width.
<a href="accordion-visible.json">Raw samples and paint counts</a> ·
<a href="../components/accordion/">Try Accordion</a></p>"""
    accordion_runs = []
    for filename in ("accordion-keys-before.json", "accordion-keys.json"):
        with open(os.path.join(root, "reports/benchmarks", filename), encoding="utf-8") as src:
            accordion_runs.append(json.load(src)["runs"])
    kit_metrics += """<h2 id="accordion-keys">Accordion input and layout · historical comparison</h2>
<p>Eight commands now share one paint. Across 24 bursts each configuration
used 24 synchronous paints and no follow-up paints. The previous build
used 192 and 24 respectively. Single clicks and forced refreshes were slower.
The new controls receive browser focus directly in the preview. Older
buttons were inside a closed inspector.</p>
<p>Chromium · median / p95 in microseconds. 96 synthetic clicks per run.
Each unchanged write sample averages 128 requests. Refresh is measured
separately from click dispatch. Burst times exclude follow-up frames.</p>"""
    for before_run, after_run in zip(*accordion_runs, strict=True):
        kit_metrics += f'<h3>{after_run["width"]} px · {html.escape(after_run["variant"].upper())}</h3>'
        kit_metrics += """<div class="scroll-table"><table class="data-tbl"><thead><tr>
<th>Operation</th><th>a40be8d</th><th>Direct controls</th></tr></thead><tbody>"""
        for field, label in (("clickDispatch", "Click dispatch"), ("stepNow", "Refresh after click"),
                             ("setExpanded", "Unchanged write"), ("burst", "Eight toggles"),
                             ("forced", "Eight toggles · forced refresh per action")):
            kit_metrics += f'<tr><th scope="row">{label}</th>'
            for run in (before_run, after_run):
                metric = run["metrics"][field]
                kit_metrics += f'<td>{metric["median"]:.2f} / {metric["p95"]:.2f}</td>'
            kit_metrics += "</tr>"
        kit_metrics += "</tbody></table></div>"
    kit_metrics += """<p>Separate runs on a cloud host. Width and binary vary together.
These numbers exclude hardware input and scanout.
<a href="accordion-keys-before.json">Previous samples</a> ·
<a href="accordion-keys.json">Current samples</a> ·
<a href="../components/accordion/">Try both answers</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/tab-keys.json"), encoding="utf-8") as src:
        tab_runs = json.load(src)["runs"]
    kit_metrics += """<h2 id="tab-keys">Keyboard navigation in WebAssembly</h2>
<p>Eight arrows in one synchronous burst produced one paint. Forcing a refresh
after each key produced eight. The batched case shows only the final view.
Across both configurations, 448 idle checks produced no extra paints.</p>
<p>Median / p95 in microseconds. 96 arrows and 24 paired bursts per configuration.
Each shortcut sample averages 128 ignored Ctrl + Right events.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Operation</th>"""
    for run in tab_runs:
        kit_metrics += f'<th>{run["width"]} px · {html.escape(run["variant"].upper())}</th>'
    kit_metrics += "</tr></thead><tbody>"
    for field, label in (("arrowDispatch", "Arrow dispatch"), ("stepNow", "Refresh after arrow"),
                         ("ignoredDispatch", "Ignored shortcut"), ("burst", "Eight arrows · one refresh"),
                         ("forced", "Eight arrows · forced refresh per key")):
        kit_metrics += f'<tr><th scope="row">{label}</th>'
        for run in tab_runs:
            metric = run["metrics"][field]
            kit_metrics += f'<td>{metric["median"]:.2f} / {metric["p95"]:.2f}</td>'
        kit_metrics += "</tr>"
    kit_metrics += """</tbody></table></div><p>Synthetic events in Chromium with the inspector closed.
Viewport and binary vary together. Timings exclude hardware input and scanout.
<a href="tab-keys.json">Raw samples</a> · <a href="../components/tabs/">Try the keyboard controls</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/focus-ring.json"), encoding="utf-8") as src:
        rings = json.load(src)
    kit_metrics += """<h2 id="focus-ring">Keyboard focus after reordering</h2>
<p>Each frame reverses the registration order. The previous build lost the
selected ID in every measured frame. The updated ring kept it in every frame.</p>
<p>Median / p95 in nanoseconds of thread CPU time per rebuild and lookup.
Each sample averages a batch of frames. 20 alternating pairs per size.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Controls</th>
<th>e986077 · lost focus</th><th>Stable focus</th></tr></thead><tbody>"""
    for size in ("16", "64", "256"):
        kit_metrics += f'<tr><th scope="row">{size}</th>'
        for variant in ("baseline", "current"):
            stat = rings[variant]["sizes"][size]
            kit_metrics += f'<td>{stat["median"]:.1f} / {stat["p95"]:.1f}</td>'
        kit_metrics += "</tr>"
    kit_metrics += """</tbody></table></div><p>The smaller groups took more CPU time.
The full ring retained all 256 slots. This native microbenchmark excludes
painting, event dispatch and browser work. <a href="focus-ring.json">Raw samples</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/agent-focus.json"), encoding="utf-8") as src:
        focus = json.load(src)
    kit_metrics += """<h2 id="modal-focus">Native focus isolation · checkbox control</h2>
<p>Ordinary clicks with no dialog open. Each build ran 1,600 flips in 16 alternating
pairs on Xvfb. Median / p95 in microseconds. Lower is faster.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Stage</th>
<th>ca5f5ad</th><th>Scoped focus</th></tr></thead><tbody>"""
    for field, label in (("observedNs", "Action to verified pixel"), ("submitNs", "Action to submission"),
                         ("threadNs", "Client CPU to submission"), ("denseNs", "Full image"),
                         ("repeatNs", "Identical image")):
        kit_metrics += f'<tr><th scope="row">{label}</th>'
        for variant in ("baseline", "current"):
            stat = focus[variant]["summary"][field]
            kit_metrics += f'<td>{stat["median"]/1000:.1f} / {stat["p95"]/1000:.1f}</td>'
        kit_metrics += "</tr>"
    kit_metrics += """</tbody></table></div><p>Median submission stayed within 1 µs.
Both direct presentation controls had higher p95. Server readback includes polling.
Dialog animation, hardware GPU latency and scanout are outside this measurement.
<a href="agent-focus.json">Download paired samples</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/x11-motion.json"), encoding="utf-8") as src:
        motion = json.load(src)["builds"]
    with open(os.path.join(root, "reports/benchmarks/x11-motion-controls.json"), encoding="utf-8") as src:
        controls = json.load(src)
    kit_metrics += """<h2 id="x11-motion">Continuous full-frame updates on X11</h2>
<p>Every pixel changes for 64 consecutive frames. The new color conversion lets GCC
process multiple pixels per instruction. Each build ran 12 times at each size on Xvfb.
Numbers show median / p95 in microseconds. Lower is faster.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Window</th><th>Build</th>
<th>Preparation</th><th>Xlib</th><th>Presentation</th></tr></thead><tbody>"""
    for size in ("180x240", "800x450"):
        for name, label in (("original", "Full · 1f315bd"), ("rows", "Rows · 9daba17"), ("candidate", "Vectorized rows")):
            timings = motion[name]["summary"][size]
            kit_metrics += f'<tr><td>{size}</td><th scope="row">{label}</th>'
            for key in ("prepareNs", "xlibNs", "presentNs"):
                t = timings[key]
                kit_metrics += f'<td>{t["median"]/1000:.1f} / {t["p95"]/1000:.1f}</td>'
            kit_metrics += "</tr>"
    kit_metrics += """</tbody></table></div>
<p>Presentation includes preparation and Xlib calls. The server finishes pending work
after each burst, then a separate connection checks every final pixel.
This test excludes physical scanout and GPU rendering.
<a href="x11-motion.json">Full-frame samples and server waits</a></p>
<h3>Small updates and repeats</h3>
<p>16 alternating pairs with 1,600 checkbox changes per build. A change still sends only
12,960 image bytes. Identical frames send none. The median time to verify a checkbox
fell while its p95 rose slightly.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Metric in µs</th>
<th>Rows · 9daba17</th><th>Vectorized rows</th></tr></thead><tbody>"""
    for key, label in (("submitNs", "Checkbox submission"), ("observedNs", "Checkbox verified"),
                       ("denseNs", "Dense before repeat"), ("repeatNs", "Identical repeat")):
        kit_metrics += f'<tr><th scope="row">{label}</th>'
        for series in ("baseline", "current"):
            t = controls[series]["summary"][key]
            kit_metrics += f'<td>{t["median"]/1000:.1f} / {t["p95"]/1000:.1f}</td>'
        kit_metrics += "</tr>"
    kit_metrics += '</tbody></table></div><p><a href="x11-motion-controls.json">Control samples</a></p>'
    with open(os.path.join(root, "reports/benchmarks/x11-stages.json"), encoding="utf-8") as src:
        stages = json.load(src)
    before, after = (stages[key]["summary"] for key in ("baseline", "current"))
    saved = 100 * (1 - after["imageBytes"]["median"] / before["imageBytes"]["median"])
    kit_metrics += f"""<h2 id="x11-stages">X11 updates by changed row</h2>
<p>Each checkbox flip sent <strong>{saved:.1f}% fewer image bytes</strong> to Xlib in this
180 × 240 software window. The client sent the 18 rows containing the change and
reused the retained image to restore exposed contents.</p>
<p>16 alternating pairs · 1,600 flips per build · Xvfb and the client on separate CPUs.
Values show median / p95 in microseconds. Lower is faster.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Stage</th>
<th>Full image · 1f315bd</th><th>Changed rows</th></tr></thead><tbody>"""
    for field, label in (("observedNs", "Action to verified pixel"), ("submitNs", "Action to submission"),
                         ("renderNs", "Software renderer"), ("xlibNs", "XPutImage and XFlush"),
                         ("threadNs", "Client CPU to submission"), ("postSubmitNs", "Post-submit checks"),
                         ("denseNs", "Control · all pixels change"), ("repeatNs", "Control · identical image")):
        kit_metrics += f'<tr><th scope="row">{label}</th>'
        for case in (before, after):
            kit_metrics += f'<td>{case[field]["median"]/1000:.1f} / {case[field]["p95"]/1000:.1f}</td>'
        kit_metrics += "</tr>"
    kit_metrics += """</tbody></table></div>
<p>Renderer and Xlib times overlap the submission interval. Post-submit checks include
property validation and polling a second X connection. The last two rows time direct
presentation separately. Full-image changes were slower, while identical images
required no upload. Physical display latency and GPU performance remain unmeasured.
<a href="x11-stages.json">Raw timings and executable hashes</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/agent-x11.json"), encoding="utf-8") as src:
        x11 = json.load(src)["summary"]
    kit_metrics += f"""<h2 id="agent-x11">Native checkbox on Linux</h2>
<p>An agent checks the allowed actions, toggles a checkbox and submits a frame.
A second X11 connection waits for the matching pixel. Each row starts at the action query.</p>
<table><thead><tr><th>Endpoint</th><th>Median</th><th>p95</th></tr></thead><tbody>
<tr><td>Frame submitted</td><td>{x11["submitted"]["medianUs"]:.1f} µs</td><td>{x11["submitted"]["p95Us"]:.1f} µs</td></tr>
<tr><td>Pixel observed</td><td>{x11["observed"]["medianUs"]:.1f} µs</td><td>{x11["observed"]["p95Us"]:.1f} µs</td></tr>
</tbody></table>
<p>300 transitions in three Xvfb sessions. The 180 × 240 window uses software rendering.
Observation includes property checks and XGetImage polling. Physical input, scanout and GPU timing
are outside this test. <a href="agent-x11.json">Raw samples and binary digest</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/agent-x11-modal.json"), encoding="utf-8") as src:
        paired = json.load(src)
    kit_metrics += """<h2 id="agent-modal">Checkbox timing after modal isolation</h2>
<p>Eight pairs of Xvfb runs alternate the starting build on CPUs 2 and 3.
Each build toggles a background checkbox 800 times with no dialog present.
The timer starts before checking available actions. Times are pooled in microseconds.</p>
<table><thead><tr><th>Build</th><th>Submit median / p95</th><th>Observe median / p95</th></tr></thead><tbody>"""
    for key, label in (("baseline", "8125eeb"), ("current", "Modal isolation")):
        timing = paired[key]["summary"]
        kit_metrics += f"<tr><td>{label}</td>"
        for endpoint in ("submitted", "observed"):
            values = timing[endpoint]
            kit_metrics += f'<td>{values["medianUs"]:.1f} / {values["p95Us"]:.1f}</td>'
        kit_metrics += "</tr>"
    kit_metrics += """</tbody></table><p>Both medians fell and both p95s rose. Run-to-run
variation was large. These results do not establish a consistent speedup.
<a href="agent-x11-modal.json">Paired samples and binary hashes</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/platform-registry.json"), encoding="utf-8") as src:
        targets = json.load(src)
    baseline, current = (targets["format"][key] for key in ("withAgents", "withPlatforms"))
    kit_metrics += f"""<h2 id="platform-registry">Platform discovery size</h2>
<p>Adding {targets["gallery"]} gallery examples, {targets["wasm"]} WASM scenes and
{targets["native"]} native entries takes the registry from {baseline["bytes"]:,}
to {current["bytes"]:,} bytes, or from {baseline["gzip9"]:,} to {current["gzip9"]:,}
bytes with local gzip level 9. Single examples still ship without the registry.
<a href="platform-registry.json">File sizes and digest</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/form-errors.json"), encoding="utf-8") as src:
        form_errors = json.load(src)
    kit_metrics += """<h2 id="form-errors">Finding invalid fields</h2>
<p>Both methods return the same ordered IDs. The first takes IDs from errors().
The second calls inspect() for every known field ID. Median microseconds per list,
lower is faster. The last fields are blank.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Run</th><th>Form</th><th>Fields</th>
<th>Errors</th><th>errors()</th><th>Individual inspect()</th></tr></thead><tbody>"""
    for case in form_errors["cases"]:
        med = case["median"]
        kit_metrics += (f'<tr><td>{case["session"]}</td><td>{html.escape(case["kind"])}</td>'
                        f'<td>{case["size"]}</td><td>{case["count"]}</td>'
                        f'<td>{med["errors"]:.2f}</td><td>{med["inspect"]:.2f}</td></tr>')
    kit_metrics += """</tbody></table></div>
<p>Two Chromium 156 launches, 18 paired blocks per case. Excludes setup, validation and rendering.
Bulk lookup skipped most availability checks in lists with one error. Small forms and lists
with every field invalid showed mixed results. <a href="form-errors.json">Samples and hashes</a> ·
<a href="../ui/account.html">Account</a> · <a href="../ui/settings.html">Settings</a> ·
<a href="../ui/invitations.html">Invitations</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/invitation-visible.json"), encoding="utf-8") as src:
        visible = json.load(src)
    kit_metrics += """<h2 id="invitation-visible">Visible invitation forms and error focus</h2>
<p>The first preview finds a blank final field. The retry changes it to a duplicate without
an input event. Both submissions move focus from Preview to that field.
Median milliseconds per submission. Focus time is included in total time.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Run</th><th>Width</th><th>Rows</th>
<th>Preview</th><th>Before</th><th>After</th><th>Focus before</th><th>Focus after</th></tr></thead><tbody>"""
    for case in visible["cases"]:
        med = case["median"]
        for key in ("First", "Late"):
            kit_metrics += (f'<tr><td>{case["session"]}</td><td>{case["width"]}</td><td>{case["size"]}</td>'
                            f'<td>{key}</td><td>{med["before"+key]:.3f}</td><td>{med["after"+key]:.3f}</td>'
                            f'<td>{med["before"+key+"Focus"]:.3f}</td><td>{med["after"+key+"Focus"]:.3f}</td></tr>')
    kit_metrics += """</tbody></table></div>
<p>Two Chromium 156 launches against d00982a, 18 alternating pairs per viewport and size.
CSS and forced layout included. Screen presentation and physical input excluded.
At 250 rows the late retry improved while first previews took longer. Ten-row results varied.
<a href="invitation-visible.json">Raw samples and hashes</a> ·
<a href="../ui/invitations.html">Invitation API</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/invitation-preview.json"), encoding="utf-8") as src:
        previews = json.load(src)
    kit_metrics += """<h2 id="invitation-preview">Retrying an unchanged invitation list</h2>
<p>The last field is blank. Other fields contain distinct addresses (unique) or copies of one
address (dense). The <a href="../ui/invitations.html">editor</a> rereads every address before
reusing duplicate groups. The first edit after each retry changes the first address.
Median microseconds per operation, lower is faster.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Run</th><th>Rows</th><th>Group</th>
<th>Retry before</th><th>Retry after</th><th>Edit before</th><th>Edit after</th></tr></thead><tbody>"""
    for case in previews["cases"]:
        med = case["median"]
        kit_metrics += (f'<tr><td>{case["session"]}</td><td>{case["size"]}</td><td>{html.escape(case["scenario"])}</td>'
                        f'<td>{med["beforePreview"]:.1f}</td><td>{med["afterPreview"]:.1f}</td>'
                        f'<td>{med["beforeCorrection"]:.1f}</td><td>{med["afterCorrection"]:.1f}</td></tr>')
    kit_metrics += """</tbody></table></div>
<p>Two Chromium 156 launches against d05847c. Each of 18 paired blocks runs 24 cycles at 10 rows
or six at 500. Hidden forms exclude layout and paint. Retry improved at 500 rows. Small forms
and first edits gave mixed results. <a href="invitation-preview.json">Samples and source hashes</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/invitation-edits.json"), encoding="utf-8") as src:
        edits = json.load(src)
    kit_metrics += """<h2 id="invitation-edits">Correcting an invalid invitation list</h2>
<p>The first address alternates between a unique value and a malformed or duplicate address.
The last field stays empty. Each edit updates affected rows. Preview still checks the full
<a href="../ui/invitations.html">list</a>. Median microseconds per operation, lower is faster.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Run</th><th>Rows</th><th>Edit</th>
<th>Input before</th><th>Input after</th><th>Preview before</th><th>Preview after</th></tr></thead><tbody>"""
    for case in edits["cases"]:
        med = case["median"]
        kit_metrics += (f'<tr><td>{case["session"]}</td><td>{case["size"]}</td><td>{html.escape(case["scenario"])}</td>'
                        f'<td>{med["beforeEdit"]:.1f}</td><td>{med["afterEdit"]:.1f}</td>'
                        f'<td>{med["beforePreview"]:.1f}</td><td>{med["afterPreview"]:.1f}</td></tr>')
    kit_metrics += """</tbody></table></div>
<p>Two Chromium 156 launches against 087324e. Each of 18 paired blocks runs 24 input events
and four repeated invalid previews. Hidden forms exclude layout and paint. In that revision preview rebuilt
the duplicate index and took longer in several runs, especially at 10 rows.
<a href="invitation-edits.json">Samples and source hashes</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/invitation-rows.json"), encoding="utf-8") as src:
        mutations = json.load(src)
    kit_metrics += """<h2 id="invitation-rows">Adding and removing recipients</h2>
<p>Each cycle removes the first or next-to-last recipient and appends a new row.
The <a href="../ui/invitations.html">editor</a> now inserts a complete row and renumbers
only the recipients after a deletion. Median microseconds per operation, lower is faster.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Run</th><th>Rows</th><th>Removed</th>
<th>Remove before</th><th>Remove after</th><th>Add before</th><th>Add after</th></tr></thead><tbody>"""
    for case in mutations["cases"]:
        med = case["median"]
        kit_metrics += (f'<tr><td>{case["session"]}</td><td>{case["size"]}</td><td>{html.escape(case["position"])}</td>'
                        f'<td>{med["beforeRemove"]:.1f}</td><td>{med["afterRemove"]:.1f}</td>'
                        f'<td>{med["beforeAdd"]:.1f}</td><td>{med["afterAdd"]:.1f}</td></tr>')
    kit_metrics += """</tbody></table></div>
<p>Two Chromium 156 launches against 2b7c805. Each of 18 paired blocks runs 12 cycles.
Hidden forms isolate scripted clicks and observer work. Excludes layout, paint and invalid-list
revalidation. Small lists showed mixed removal results.
<a href="invitation-rows.json">Raw samples and source hashes</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/form-inspect.json"), encoding="utf-8") as src:
        form_reads = json.load(src)
    with open(os.path.join(root, "reports/benchmarks/account-inspect.json"), encoding="utf-8") as src:
        account_reads = json.load(src)
    kit_metrics += """<h2 id="form-inspect">Inspecting form controls by ID</h2>
<p>Median microseconds per lookup in idle <a href="../ui/account.html">account forms</a>, <a href="../ui/settings.html">settings</a>
and <a href="../ui/invitations.html">team invitations</a>. Lower is faster.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Run</th><th>Form</th>
<th>Recipients</th><th>inspect()</th><th>Exact selector</th><th>Full scan</th></tr></thead><tbody>"""
    for case in account_reads["cases"] + form_reads["cases"]:
        med = case["median"]
        count = case["size"] if case["kind"] == "invitations" else "—"
        kit_metrics += (f'<tr><td>{case["session"]}</td><td>{html.escape(case["kind"])}</td>'
                        f'<td>{count}</td><td>{med["inspect"]:.2f}</td><td>{med["selector"]:.2f}</td>'
                        f'<td>{med["scan"]:.2f}</td></tr>')
    kit_metrics += """</tbody></table></div>
<p>Two Chromium 156 launches per report at 1360 × 900. Each of 18 timed blocks per method queries 1,000 IDs with
20% misses. Methods rotate and must agree on all results. DOM methods reuse the form phase.
Excludes mounting, layout, colors and painting.
Account reads also check the native form owner. On these small forms the selector and indexed
times can be close. <a href="account-inspect.json">Account samples and hashes</a> ·
<a href="form-inspect.json">Settings and invitation samples</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/task-add.json"), encoding="utf-8") as src:
        additions = json.load(src)
    kit_metrics += """<h2 id="task-add">Adding tasks after an import</h2>
<p>The <a href="../ui/tasks.html">task board</a> skips occupied IDs in groups of 32.
Dense imports supply local-1 through local-N. Deleted imports remove the first two
before adding. Sparse keys use even suffixes. Zeros adds a leading zero to each suffix.
Ordinary keys begin with k.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Run</th><th>Tasks</th><th>IDs</th>
<th>Mount before</th><th>Mount after</th><th>First before</th><th>First control</th><th>First after</th>
<th>Second after</th><th>After undo</th></tr></thead><tbody>"""
    for case in additions["cases"]:
        values = case["median_ms"]
        kit_metrics += f'<tr><td>{case["session"]}</td><td>{case["count"]:,}</td><td>{html.escape(case["kind"])}</td>'
        for key, versions in (("mount", ("base","after")), ("first", ("base","control","after")),
                              ("second", ("after",)), ("afterUndo", ("after",))):
            for series in versions:
                kit_metrics += f'<td>{values[series][key]:.3f}</td>'
        kit_metrics += "</tr>"
    kit_metrics += """</tbody></table></div>
<p>Median milliseconds in Chromium 156, ten cards per column. Three warmups and 12 rotating rounds.
Control repeats 7e5f9ad. At 100,000 dense IDs first addition improved in both sessions, while mount times increased. The 10,000 dense results were mixed. Each addition opens the editor, sets a title and saves through forced
layout. Mount is separate. No network, human typing time or paint.
<a href="task-add.json">Samples, module hashes and memory measurements</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/task-setup.json"), encoding="utf-8") as src:
        setup = json.load(src)
    kit_metrics += """<h2 id="task-setup">Task board startup and memory</h2>
<p>The <a href="../ui/tasks.html">task board</a> now groups rows during validation and
reserves deleted local IDs only when a future task could reuse them.
Median mount time in milliseconds includes forced layout. Control repeats the previous
code in a separate module. The old build predates inspection.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Run</th><th>Tasks</th><th>Page size</th>
<th>Key prefix</th><th>Old 852a439</th><th>Before 60f23b7</th><th>Control</th><th>After</th></tr></thead><tbody>"""
    for case in setup["cases"]:
        prefix = "local-" if case["local"] else "k"
        kit_metrics += f'<tr><td>{case["session"]}</td><td>{case["count"]:,}</td><td>{case["size"] or "All"}</td><td>{prefix}</td>'
        for series in ("old", "base", "control", "after"):
            kit_metrics += f'<td>{case["median_ms"][series]:.3f}</td>'
        kit_metrics += "</tr>"
    kit_metrics += """</tbody></table></div>
<p>Two Linux Chromium 156 sessions, four warmups and 20 rotating rounds. At 100,000 tasks
with ten mounted cards the median fell in both sessions. With 100 visible cards from
10,000 tasks both medians rose slightly. The original slowdown did not recur consistently.</p>
<p>V8 heap increase after forced collection for 100,000 inputs and ten cards:</p><ul>"""
    for heap in setup["heap"]:
        values = heap["median_bytes"]
        kit_metrics += f'<li>Run {heap["session"]} · {values["base"]:,} → {values["after"]:,} bytes</li>'
    kit_metrics += """</ul><p>Four samples per build per session. Input creation, paint,
native DOM memory and peak process memory are excluded.
<a href="task-setup.json">Raw samples, phase timings and hashes</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/workspace-inspect.json"), encoding="utf-8") as src:
        workspace = json.load(src)
    kit_metrics += """<h2 id="workspace-inspect">Task and project control lookup</h2>
<p>Read a <a href="../ui/tasks.html">task edit button</a> or a
<a href="../ui/projects.html">project pin</a> by ID. Each local collection has 10,000 records.
The table shows median mount time in milliseconds and state lookup in microseconds per query.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Run</th><th>Module</th><th>Mounted cards</th>
<th>Mount before</th><th>Mount after</th><th>Inspect</th><th>Selector</th><th>Scan</th></tr></thead><tbody>"""
    for case in workspace["cases"]:
        kit_metrics += f'<tr><td>{case["session"]}</td><td>{html.escape(case["kind"])}</td><td>{case["size"]}</td>'
        for metric in ("before", "after", "inspect", "selector", "scan"):
            kit_metrics += f'<td>{case["median"][metric]:.3f}</td>'
        kit_metrics += "</tr>"
    kit_metrics += """</tbody></table></div>
<p>Chromium 156. Three warmups, 18 rounds and 20 misses per 100 lookups.
Mount includes forced layout and compares against 852a439. Task mounts took longer in both runs.
Inspection checks card ownership and modal availability. It outperformed selectors at 100 cards.
At ten cards results were mixed. No paint, geometry reads during lookup or network timing.
<a href="workspace-inspect.json">Samples and hashes</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/inbox-inspect.json"), encoding="utf-8") as src:
        inspection = json.load(src)
    kit_metrics += """<h2 id="inbox-inspect">Inspect one notification by ID</h2>
<p>Call <a href="../ui/inbox.html"><code>inbox.inspect(id)</code></a> for button state.
Add <code>{bounds:true}</code> to measure that button. State columns are microseconds
per query. Bounds columns are milliseconds for the fourth row after initial host layout.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Session</th><th>Rows</th>
<th>State · inspect</th><th>State · selector</th><th>State · scan</th>
<th>Bounds · inspect</th><th>Bounds · selector</th><th>Bounds · all rows</th></tr></thead><tbody>"""
    for case in inspection["cases"]:
        kit_metrics += f'<tr><td>{case["session"]}</td><td>{case["size"]}</td>'
        for metric in ("inspect", "selector", "scan", "one", "direct", "all"):
            kit_metrics += f'<td>{case["median"][metric]:.4f}</td>'
        kit_metrics += "</tr>"
    kit_metrics += """</tbody></table></div>
<p>Chromium 156, deferred layout enabled. Three warmups and 18 rotating rounds.
State blocks use 100 queries with 20 misses. Bounds use fresh mounts. Direct selectors
returned bounds faster here. The component also checks ownership and modal availability.
Reading all rows forces deferred work. No paint, network or mount timing.
<a href="inbox-inspect.json">Samples and module hashes</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/inbox-layout.json"), encoding="utf-8") as src:
        layout_results = json.load(src)
    kit_metrics += """<h2 id="inbox-layout">Visible rows and full geometry scans</h2>
<p>The <a href="../ui/inbox.html">inbox</a> keeps exact layout by default.
Opt in with <code>deferOffscreen:true</code> to let the browser defer work after row ten while the inbox has no focus.
At 50 rows this reduced time to visible button bounds in both sessions, but measuring every
button became slower. Estimated heights can change during scrolling.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Session</th><th>Rows</th>
<th>Comparison</th><th>Visible base</th><th>Visible test</th><th>All base</th><th>All test</th></tr></thead><tbody>"""
    for case in layout_results["cases"]:
        label = "Same code" if case["comparison"] == "control" else "Opt-in"
        kit_metrics += f'<tr><td>{case["session"]}</td><td>{case["size"]}</td><td>{label}</td>'
        kit_metrics += "".join(f"<td>{value:.3f}</td>" for value in case["medians_ms"]) + "</tr>"
    kit_metrics += """</tbody></table></div>
<p>Median milliseconds from programmatic Next at the top of a 760 px host.
Each comparison uses 30 alternating pairs after six warmups in Chromium 156.
Visible includes bounds through the first offscreen button. All continues through every button.
Same-code differences show run variability. Ten rows use normal layout in both versions.
No network, scroll or paint timing.
<a href="inbox-layout.json">Trace summary, paired samples and hashes</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/inbox-binding.json"), encoding="utf-8") as src:
        binding = json.load(src)
    kit_metrics += """<h2 id="inbox-binding">Agent metadata and page changes</h2>
<p>Two Chromium 156 sessions compare the agent module from 9cc0d9e with the updated module.
Each row shows medians in milliseconds over 40 alternating pairs after eight warmups.
Refresh measures an unchanged inbox. Next includes an immediate host response and forced layout.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Session</th><th>Rows</th>
<th>Refresh before</th><th>Refresh after</th><th>Next before</th><th>Next after</th></tr></thead><tbody>"""
    for case in binding["cases"]:
        kit_metrics += f'<tr><td>{case["session"]}</td><td>{case["size"]}</td>'
        for metric in ("refresh", "next"):
            for series in ("before", "after"):
                kit_metrics += f'<td>{case["median_ms"][metric][series]:.4f}</td>'
        kit_metrics += "</tr>"
    kit_metrics += """</tbody></table></div>
<p>Refresh improved in both sessions. Next was faster at ten rows and slower at fifty.
The host reports 100,000 items. No network or paint timing is included.
<a href="inbox-binding.json">Paired measurements and hashes</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/inbox-source.json"), encoding="utf-8") as src:
        inbox_source = json.load(src)
    kit_metrics += """<h2 id="inbox-source">Loading one notification page at a time</h2>
<p>Compare the <a href="../ui/inbox.html">host page API</a> with a full local snapshot.
The synthetic host produces ten items per request and reports the logical total.
Each run opens two pages. Median milliseconds to ready include forced layout.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Total</th>
<th>Rows generated</th><th>Page mount</th><th>Local mount</th>
<th>Next page</th><th>Local next</th></tr></thead><tbody>"""
    for case in inbox_source["cases"]:
        kit_metrics += f'<tr><td>{case["size"]:,}</td><td>{case["generated"]}</td>'
        for key in ("mount", "localMount", "next", "localNext"):
            value = case["median_ms"][key]
            kit_metrics += '<td>—</td>' if value is None else f'<td>{value:.3f}</td>'
        kit_metrics += '</tr>'
    kit_metrics += """</tbody></table></div>
<p>Chromium 156, three warmups and 16 rounds. Host generation is timed. Local fixture preparation
is excluded. The million-item case uses a simulated total and has no full local comparison.
No remote database, network, heap measurement or screen presentation is included.
<a href="inbox-source.json">Samples and module hashes</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/inbox.json"), encoding="utf-8") as src:
        inbox = json.load(src)
    with open(os.path.join(root, "reports/benchmarks/inbox-cursor.json"), encoding="utf-8") as src:
        paired_inbox = json.load(src)
    def filter_wins(pattern):
        case = next(c for c in paired_inbox["cases"] if c["size"] == 100000 and c["pattern"] == pattern)
        before = case["baseline"]["samples_ms"]["filter"]
        after = case["candidate"]["samples_ms"]["filter"]
        wins = sum(new < old for old, new in zip(before, after, strict=True))
        return f"{wins} of {len(before)}"

    kit_metrics += """<h2 id="inbox">Notification inbox</h2>
<p>The <a href="../ui/inbox.html">inbox</a> now searches a compact array of unread flags until
the page is full. It still stores the full snapshot. The previous release collected every
matching key before showing the first page. Median milliseconds before → after, ten rows per page.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Items</th><th>Unread at start</th>
<th>Mount</th><th>Toggle</th><th>Filter</th><th>Mark first unread</th><th>Mark all</th></tr></thead><tbody>"""
    for case in paired_inbox["cases"]:
        kit_metrics += f'<tr><td>{case["size"]:,}</td><td>{case["initial_unread"]:,}</td>'
        for key in ("mount", "toggle", "filter", "remove", "markAll"):
            before = case["baseline"]["median_ms"][key]
            after = case["candidate"]["median_ms"][key]
            kit_metrics += f'<td>{before:.3f} → {after:.3f}</td>'
        kit_metrics += '</tr>'
    kit_metrics += f"""</tbody></table></div>
<p>Three Chromium 156 launches, each with three warmups and 16 alternating pairs.
Includes forced layout and synchronous focus handling, excludes deferred observers and presentation.
At 100,000 items the filter was faster in {filter_wins("regular")} regular pairs and {filter_wins("sparse")} sparse pairs.
In the sparse case only every 5,000th record starts unread. Mount timings varied across launches.
Mark all now clears a byte per record
and some cases were slower. <a href="inbox-cursor.json">Paired samples and source hashes</a></p>
<h3>Original inbox measurements at b6b926b</h3>
<p>Separate run in milliseconds. This earlier sequence skipped marking the first filtered row.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Items</th><th>Elements</th>
<th>Mount</th><th>Toggle one</th><th>Unread filter</th><th>Mark all read</th></tr></thead><tbody>"""
    for sample in inbox["cases"]:
        kit_metrics += f'<tr><td>{sample["size"]:,}</td><td>{sample["nodes"]}</td>'
        for key in ("mount", "toggle", "filter", "markAll"):
            kit_metrics += f'<td>{sample["median_ms"][key]:.2f}</td>'
        kit_metrics += '</tr>'
    kit_metrics += """</tbody></table></div>
<p>Chromium 156 at 1360 × 900, 760 px host, three warmups and 15 rounds.
Includes forced layout. Excludes sample generation, deferred observers and presentation.
<a href="inbox.json">Raw samples and source hashes</a></p>"""
    kit_metrics += performance_charts.kit_drawer(table_report_data("kit-drawer"))
    kit_metrics += performance_charts.period_months(table_report_data("period-months"))
    kit_metrics += performance_charts.period_keys(table_report_data("period-keys"))
    table_report_data("rating-delivery-pilot")
    kit_metrics += performance_charts.kit_payload(table_report_data("kit-payload"), table_report_data("rating-modules"))
    kit_metrics += performance_charts.scale_cache(table_report_data("scale-cache"))
    kit_metrics += performance_charts.rating_delivery(table_report_data("rating-delivery"))
    kit_metrics += performance_charts.rating_input(table_report_data("rating-input"))
    kit_metrics += performance_charts.range_input(table_report_data("range-input"))
    kit_metrics += performance_charts.split_resize(table_report_data("split-resize"))
    kit_metrics += performance_charts.otp_edits(table_report_data("otp-edits"))
    kit_metrics += performance_charts.otp_input(table_report_data("otp-input"))
    kit_metrics += performance_charts.code_paste(table_report_data("code-paste"))
    kit_metrics += performance_charts.gallery_fields(table_report_data("gallery-fields"))
    kit_metrics += performance_charts.field_codes(table_report_data("field-codes"))
    kit_metrics += performance_charts.task_errors(table_report_data("task-errors"))
    kit_metrics += performance_charts.task_focus(table_report_data("task-focus"))
    kit_metrics += performance_charts.task_mutation(
        table_report_data("task-mutation"), table_report_data("task-mutation-setup"))
    kit_metrics += performance_charts.task_reveal(
        table_report_data("task-reveal"), table_report_data("task-reveal-setup"))
    with open(os.path.join(root, "reports/benchmarks/task-pages.json"), encoding="utf-8") as src:
        lane_samples = json.load(src)
    kit_metrics += """<h2 id="task-pages">Independent task columns</h2>
<p>Compare a full board and six cards per column. Both start with the same
visible task. Edit it, move it from To do to In progress, delete and undo.
The last pair starts with all 900 tasks in To do.
<a href="../ui-kit/#example-tasks">Try adding a third card in the two-card demo</a>.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Tasks</th>
<th>Per column</th><th>Mount</th><th>Edit</th><th>Move</th><th>Delete</th>
<th>Undo</th><th>Next</th><th>Elements</th></tr></thead><tbody>"""
    for sample in lane_samples["results"]:
        distribution = " · one column" if sample["distribution"] == "skewed" else ""
        limit = sample["pageSize"] or "All"
        kit_metrics += f'<tr><td>{sample["rows"]}{distribution}</td><td>{limit}</td>'
        for operation in ("mount", "edit", "move", "delete", "undo", "next"):
            ms = sample["summary_ms"].get(operation)
            kit_metrics += f'<td>{ms["median"]:.2f} / {ms["p95"]:.2f}</td>' if ms else '<td>—</td>'
        kit_metrics += f'<td>{sample["body_descendant_elements"]["mounted"]}</td></tr>'
    kit_metrics += """</tbody></table></div>
<p>Median / p95 milliseconds. Linux Chromium 156 at 1360 × 900, two warmups
and 12 alternating pairs. Includes forced layout. Excludes paint, input
generation and deferred observers. Next advances To do once after undo.
Elements count attached body descendants on mount. Paging keeps all data
and defers rendering unseen cards. Full traversal is checked separately.
<a href="task-pages.json">Raw samples, traversal counts and sizes</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/tasks.json"), encoding="utf-8") as src:
        task_samples = json.load(src)
    kit_metrics += """<h2 id="tasks">Editing a task board · initial layout experiment</h2>
<p><a href="../ui-kit/#example-tasks">Try the board</a>. Each trial edits the last
Done card, moves it to To do, deletes it and restores it. Median / p95 milliseconds.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Tasks</th>
<th>Layout</th><th>Mount</th><th>Edit</th><th>Move</th><th>Delete</th>
<th>Undo</th><th>Elements</th></tr></thead><tbody>"""
    for sample in task_samples["results"]:
        mode = {"default":"Shipped", "visible":"Always render", "early":"Defer earlier"}[sample["mode"]]
        kit_metrics += f'<tr><td>{sample["rows"]}</td><td>{mode}</td>'
        for operation in ("mount", "edit", "move", "delete", "undo"):
            ms = sample["summary_ms"][operation]
            kit_metrics += f'<td>{ms["median"]:.2f} / {ms["p95"]:.2f}</td>'
        kit_metrics += f'<td>{sample["body_descendant_elements"]["mounted"]}</td></tr>'
    kit_metrics += """</tbody></table></div>
<p>Columns with more than 96 cards defer offscreen content where supported.
The 90-task comparison forces earlier deferral. At 360 and 900 tasks the
alternative lays out all cards. The DOM still holds every task and editing
locks the entire board. Prefer small boards for frequent editing.</p>
<p>Chromium 156 on Linux at 1360 × 900. Equal columns, two warmups and 20 trials
per mode, alternating order when comparing modes. Includes forced layout,
excludes paint, deferred observers and human input.
<a href="tasks.json">Samples and sizes</a> · <a href="tasks-early.json">Earlier threshold experiment</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/project-jump.json"), encoding="utf-8") as src:
        journeys = json.load(src)
    kit_metrics += """<h2 id="project-jump">Reaching page 84</h2>
<p>Find the last four of 1,000 projects at 12 cards per page. Compare 83 Next clicks
with entering 84 and activating Go. Each route verifies the final project keys
and keyboard focus. <a href="../ui-kit/#example-projects">Try the two-page demo</a>.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Route</th>
<th>Script operations</th><th>Mount</th><th>One Next</th><th>One Previous</th>
<th>First to last</th></tr></thead><tbody>"""
    for sample in journeys["results"]:
        label = "Next" if sample["route"] == "next" else "Jump"
        kit_metrics += f'<tr><td>{label}</td><td>{sample["journey_operations"]["total"]}</td>'
        for op in ("mount", "next", "previous", "journey"):
            ms = sample["summary_ms"][op]
            kit_metrics += f'<td>{ms["median"]:.2f} / {ms["p95"]:.2f}</td>'
        kit_metrics += '</tr>'
    kit_metrics += """</tbody></table></div>
<p>Median / p95 milliseconds. Linux Chromium 156 at 1360 × 900. Same build,
20 alternating pairs after two warmups. Each trial mounts and steps forward
and back before the timed trip. One scripted edit replaces the entire field.
Includes forced layout after each operation, excludes asynchronous observers,
display and human typing. <a href="project-jump.json">Raw samples and counts</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/project-pages.json"), encoding="utf-8") as src:
        paging = json.load(src)
    kit_metrics += """<h2 id="project-pages">Project browser · original paging benchmark</h2>
<p>With 1,000 projects, enabling 12 cards per page brings the initial DOM
from 8,025 to 128 elements. The full data stays local. Rendering later cards
is deferred until you navigate. <a href="../ui-kit/#example-projects">Try six per page</a>.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Projects</th>
<th>Cards per page</th><th>Mount</th><th>Search</th><th>Clear</th><th>Pin</th>
<th>Next</th><th>Previous</th></tr></thead><tbody>"""
    for sample in paging["results"]:
        limit = sample["pageSize"] or "All"
        kit_metrics += f'<tr><td>{sample["rows"]}</td><td>{limit}</td>'
        for op in ("mount", "search", "clear", "pin", "next", "previous"):
            ms = sample["summary_ms"].get(op)
            kit_metrics += f'<td>{ms["median"]:.2f} / {ms["p95"]:.2f}</td>' if ms else '<td>—</td>'
        kit_metrics += '</tr>'
    kit_metrics += """</tbody></table></div>
<p>Median / p95 milliseconds. Same build, alternating modes, 20 runs after two warmups
per size in Linux Chromium 156 at 1360 × 900. Search finds the last record.
Both modes pin the twelfth visible project. Timings include forced layout,
exclude deferred observers and paint. Clearing search on 12 cards took longer
with paging. Prefer the default for small lists.
<a href="project-pages.json">Paired samples and counts</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/projects.json"), encoding="utf-8") as src:
        projects = json.load(src)
    kit_metrics += """<h2 id="projects">Original full grid · before paging</h2>
<p>Open the <a href="../ui-kit/#example-projects">project browser</a>, search for
one match, clear the search, then pin the final card. Median / p95 in milliseconds.</p>
<div class="scroll-table"><table><thead><tr><th>Cards</th><th>Mount</th>
<th>Search</th><th>Clear</th><th>Pin</th><th>Body elements</th></tr></thead><tbody>"""
    for sample in projects["results"]:
        kit_metrics += f'<tr><td>{sample["rows"]}</td>'
        for operation in ("mount", "search", "clear", "pin"):
            ms = sample["summary_ms"][operation]
            kit_metrics += f'<td>{ms["median"]:.2f} / {ms["p95"]:.2f}</td>'
        kit_metrics += f'<td>{sample["body_descendant_elements"]["mounted"]}</td></tr>'
    kit_metrics += """</tbody></table></div>
<p>Linux Chromium, 1360 × 900. Two warmups and 20 samples per size with
synchronous layout. Excludes paint, module loading and deferred observers.
Filtering retains all cards. See the paired test above for optional paging.
<a href="projects.json">Samples and module sizes</a></p>"""
    with open(os.path.join(root, "reports/benchmarks/form-reset.json"), encoding="utf-8") as src:
        reset = json.load(src)
    kit_metrics += """<h2 id="form-reset">Updating agents after a form reset</h2>
<p>Reset 12 fields in a hidden form. Compare updating the affected controls with
refreshing the whole host, including unrelated inputs. Both methods wait for
browser defaults and verify that agent state matches the cleared fields.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr>
<th>Unrelated inputs</th><th>Affected controls p50 / p95 ms</th>
<th>Whole host p50 / p95 ms</th></tr></thead><tbody>"""
    for case in reset["cases"]:
        kit_metrics += f'<tr><td>{case["siblings"]:,}</td>'
        for mode in ("targeted", "full"):
            row = case["summary"][mode]["throughTaskMs"]
            kit_metrics += f'<td>{row["median"]:.2f} / {row["p95"]:.2f}</td>'
        kit_metrics += '</tr>'
    kit_metrics += """</tbody></table></div>
<p>30 pairs per size in Linux Chromium 156. Times include timer scheduling.
With no other inputs, the targeted method had a slightly higher p95.
These measurements exclude paint. <a href="form-reset.json">Raw reset trials</a></p>
<h2 id="account-visibility">Publishing password visibility</h2>
<p>In the <a href="../ui-kit/#example-login">sign-in form</a>, the reveal button reports
its pressed state before a click returns. Updating just this button took 124.0 µs per
toggle at the median, compared with 167.25 µs for refreshing the full form.
Both methods publish immediately. Submission masks the field and disables reveal
while the request is pending.</p>
<p>Linux Chromium 156, 20 blocks of 200 programmatic clicks per method.
Includes checking agent state and a microtask yield. Excludes physical input,
paint and network latency. <a href="account-visibility.json">Raw samples</a></p>
<h2 id="account-scale">Large text and keyboard focus</h2>
<p>Across 456 focus checks in <a href="../ui-kit/#example-login">sign-in</a> and
<a href="../ui-kit/#example-forgot-password">recovery</a>, partially or fully obscured
controls fell from 74 to zero. With a 32px root font, input text grew from 16 to 32px
and field height from 44 to 53px. At a 16px root, fields still measure 44px tall.</p>
<p>Linux Chromium 156, two themes, widths of 320, 390 and 1360 CSS pixels and heights of
360 and 820. Each configuration includes validation, forward and reverse Tab and screen changes.
CSS text scaling and short windows do not simulate a physical mobile keyboard.
<a href="account-scale.json">Geometry and focus measurements</a></p>
<h2 id="gallery-startup">Stable controls while WebAssembly loads</h2>
<p>In the <a href="../ui-kit/#example-login">sign-in example</a>, the recovery button moved
706–867 CSS pixels when the original renderer appeared above the form. With the
<a href="../ui-kit/#kit-playground">playground</a> below the examples, it moved
0 pixels. All 16 taps or clicks at the original coordinates opened recovery,
including eight cases where the renderer failed to load.</p>
<p>Linux Chromium 156, both themes, widths of 320, 390, 768 and 1360 CSS pixels.
The two narrow widths use simulated touch. Scroll anchoring was disabled to expose
movement that a browser can otherwise compensate for.
<a href="gallery-startup.json">Before and after coordinates</a></p>
<h2 id="invitations">Editing a team list</h2>
<p>A role change keeps address errors intact. The <a href="../ui/invitations.html">invitation editor</a>
now skips scanning the address list when only a role changes. Submitting still checks all rows.</p>
<div class="scroll-table"><table class="data-tbl"><thead><tr><th>Recipients</th>
<th>Before (µs)</th><th>After (µs)</th></tr></thead><tbody>"""
    with open(os.path.join(root, "reports/benchmarks/invitation-roles.json"), encoding="utf-8") as src:
        for case in json.load(src)["cases"]:
            medians = case["median_us"]
            kit_metrics += (f'<tr><td>{case["rows"]}</td><td>{medians["before"]:.1f}</td>'
                            f'<td>{medians["after"]:.1f}</td></tr>')
    kit_metrics += """</tbody></table></div>
<p>Median time per role change in 24 paired blocks of 50 changes, Chromium 156.
Includes input and change events and an agent check. Hidden invalid forms exclude
layout and presentation. <a href="invitation-roles.json">Raw samples and hashes</a></p>
<p>In a ten-row <a href="../ui-kit/#example-invitations">invitation editor</a>, each cycle removes
the sixth row, adds one at the end and checks that the nine remaining rows keep their controls
and agent IDs. Two forced layouts and the identity checks are included.</p>
<p>The median of 20 block averages was 4.056 ms per cycle in desktop Chromium, with 50 cycles
per block. This excludes display time and deferred observers. After 100 remounts the attached
element count returned to baseline. <a href="invitations.json">Raw samples and source sizes</a></p>
<h2 id="settings">Edit and discard a workspace name</h2>
<p>In the <a href="../ui-kit/#example-settings">HTML preferences form</a>, a cycle edits the name, forces layout,
discards the draft and forces layout again. Across 20 blocks of 50 cycles each, the median block average was
1.071 ms per cycle and the 95th percentile was 1.418 ms. This excludes save callbacks, deferred observers and display time.</p>
<p>The standalone group totals 26,201 bytes before compression, including shared modules.
<a href="settings.json">Chromium measurements and individual file sizes</a></p>
<h2 id="app-shell">Application navigation</h2>
<p>Switching between three views in the <a href="../ui-kit/#example-app-shell">HTML app shell</a>
took 0.353 ms per switch at the median of 20 block averages. Each block ran 50 selections,
replaced the content text and forced layout in desktop Chromium. The slowest block averaged 1.050 ms.
This excludes deferred observers and screen presentation.</p>
<p>After 100 remounts the document returned to its initial element count. Detached nodes and heap usage
were not measured. <a href="app-shell.json">Raw samples and module sizes</a></p>
"""
    perf_body += """<h2 id="pointer">When moving the pointer needs a redraw</h2>
<p>Three switches, 96 pointer moves. Sweeping across the rows changed hover state six times.
Jumping to a different row on every move required all 96 paints. Both traces matched the previous
release on framebuffer and accessibility data after every move.</p>
<div class="scroll-table"><table class="data-tbl">
<thead><tr><th>Trace</th><th>Paints</th><th>Scalar (ms)</th><th>SIMD128 (ms)</th></tr></thead><tbody>"""
    for sample in pointer["summary"]:
        label = html.escape(sample["trace"].capitalize() + " · " + sample["theme"])
        old, _, new, _ = sample["rendered"]
        a, b, c, d = sample["median_ms"]
        perf_body += (f"<tr><td>{label}</td><td>{old} → {new}</td>"
                      f"<td>{a:.2f} → {c:.2f}</td><td>{b:.2f} → {d:.2f}</td></tr>")
    perf_body += """</tbody></table></div>
<p>Whole trace time before and after, median of four process medians. Node 24, CPU 2 on an AMD EPYC 9V74,
GSAP enabled at 760 × 320. Each process ran 2 warmups and 16 alternating rounds.
Includes pointer dispatch and the WASM step. Excludes browser presentation.
Paired sweep times fell by 92–93%. When every move changed rows, paired times increased by
1.1–4.2% with substantial run-to-run variation. Paired percentages use within-round ratios,
so they can differ from the ratio of the displayed medians.</p>
<p><a href="pointer-trace.json">Raw trace samples and paired changes</a> ·
<a href="pointer-forced.json">Forced redraws across all 20 scenes</a> ·
<a href="../components/switch/">Try the switch</a></p>"""
    profile = os.path.join(root, "reports/benchmarks/switch-profile.json")
    shutil.copyfile(profile, os.path.join(out_dir, "performance/switch-profile.json"))
    with open(profile, encoding="utf-8") as src:
        summary = json.load(src)["summary"]
    perf_body += """<h2 id="switch-profile">Where switch redraw time goes</h2>
<p>The earlier scalar slowdown did not repeat consistently across 24 fresh Node processes.
Software rendering accounts for most of the measured time. Each process ran both releases
in rotated order on the same logical CPU. The switch loop includes labels and separators
and uses separate instrumented builds.</p>
<div class="scroll-table"><table class="data-tbl">
<thead><tr><th>Work</th><th>Before (µs)</th><th>After (µs)</th><th>Paired change</th><th>97.73% interval</th></tr></thead><tbody>"""
    for label, variant, metric in (
        ("Scalar step", "scalar", "step"), ("Scalar renderer", "scalar", "render"),
        ("Three switches · probe", "probe", "switch_loop"), ("Scalar idle", "scalar", "idle"),
        ("SIMD128 step", "simd128", "step"), ("SIMD128 renderer", "simd128", "render"),
        ("SIMD128 idle", "simd128", "idle")):
        measurement = summary[variant][metric]
        before, after = measurement["medians_us"]
        low, high = measurement["interval_pct"]
        change = measurement["paired_change_pct"]
        perf_body += (f"<tr><td>{label}</td><td>{before:.2f}</td><td>{after:.2f}</td>"
                      f"<td>{change:+.2f}%</td><td>{low:+.2f}% to {high:+.2f}%</td></tr>")
    perf_body += """</tbody></table></div>
<p>Before and after are medians of process medians. Changes are computed within each pair first.
Positive means slower. The interval assumes independent process pairs with a common median.
Shared host load and startup order can still affect results. The SIMD128 step p95 rose from
610 to 822 µs across process medians. No browser presentation is included.</p>
<p><a href="switch-profile.json" download>Download timings, startup costs, build hashes and run order</a></p>
"""
    sections["web"] = perf_body
    shutil.copyfile(Path(root) / "scripts/live_benchmarks.js", Path(out_dir) / "performance/live.js")
    shutil.copyfile(Path(root) / "scripts/dashboard_pairs.js", Path(out_dir) / "performance/pairs.js")
    sections["live"] = """<template id="lab-controls"><script type="module" src="./live.js"></script></template>
<noscript>Enable JavaScript to run local measurements.</noscript>
<section class="demo-card" id="dashboard-pairs" data-gpui-scope="dashboard-pairs">
  <div class="demo-toolbar">
    <strong>Scalar vs SIMD128 · 40 dashboard frames</strong>
    <div class="bench-actions">
      <button type="button" class="btn-primary" id="pair-run" data-gpui-id="pair-run" disabled>Compare builds</button>
      <button type="button" class="btn-ghost" id="pair-save" data-gpui-id="pair-save" disabled>Save comparison</button>
      <button type="button" class="btn-ghost" id="pair-clear" data-gpui-id="pair-clear" disabled>Clear comparison</button>
    </div>
  </div>
  <p id="pair-output" role="status">Run both builds in a fresh worker, independent of the selected module below.</p>
  <figure class="wasm-plot" id="pair-result" hidden>
    <figcaption><span>Median time · lower is faster</span><strong></strong></figcaption>
    <div><div class="plot-row"><span>Scalar</span><svg aria-hidden="true" width="100%" height="10"><rect height="10" rx="3"/></svg><span></span></div><div class="pair-range"></div></div>
    <div><div class="plot-row"><span>SIMD128</span><svg aria-hidden="true" width="100%" height="10"><rect height="10" rx="3"/></svg><span></span></div><div class="pair-range"></div></div>
    <p>A ratio above 1 means SIMD128 took less time. Small differences can be noise.</p>
  </figure>
  <details><summary>How are the builds compared?</summary>
    <p>After one warmup per build, four pairs alternate which build runs first. The bars share a scale. The ratio divides the scalar median by the SIMD128 median. Save comparison downloads the raw times, shared trace and module hashes.</p>
    <p>Each timed call resets an 800 × 500 dashboard, steps through 40 frames, hashes the final image and tears down the window. We check sidebar width, dialog opacity and first bar height at every step plus the final 32-bit hash. Any mismatch discards the comparison.</p>
    <p>Loading, validation and screen presentation are outside the timer. These are local CPU timings. Keep this tab visible and close busy apps for a more consistent result.</p>
  </details>
</section>
<section class="demo-card">
  <div class="demo-toolbar">
    <strong id="demo-status" role="status">Loading WASM runtime...</strong>
    <div class="bench-actions">
      <button type="button" class="btn-primary" id="btn-run-benchmarks" data-gpui-id="bench-run" disabled>Run benchmarks</button>
      <button type="button" class="btn-ghost" id="bench-download" data-gpui-id="bench-download" disabled>Save JSON</button>
      <button type="button" class="btn-ghost" id="bench-clear" data-gpui-id="bench-clear" disabled>Clear</button>
    </div>
  </div>
  <p id="bench-output" role="status">Run several times to compare the median with the latest result.</p>
  <div id="bench-series" hidden>
    <figure class="wasm-plot" id="local-blend">
      <figcaption><span id="bench-count"></span><strong>Median blend time · 518,400 pixels</strong></figcaption>
      <div class="plot-row"><span>Scalar</span><svg aria-hidden="true" width="100%" height="10"><rect width="0" height="10" rx="3"/></svg><span></span></div>
      <div class="plot-row"><span id="bench-variant">Active</span><svg aria-hidden="true" width="100%" height="10"><rect width="0" height="10" rx="3"/></svg><span></span></div>
    </figure>
    <table class="bench-stats">
      <caption>Time per workload · lower is faster</caption>
      <thead><tr><th scope="col">Workload</th><th scope="col">Latest</th><th scope="col">Median</th><th scope="col">Min – max</th></tr></thead>
      <tbody></tbody>
    </table>
  </div>
  <canvas id="gpui-demo-canvas" class="gpui-canvas" width="760" height="220" tabindex="0" aria-label="Renderer diagnostics canvas"></canvas>
  <div id="demo-error" class="canvas-error" role="alert" hidden></div>
  <div id="demo-telemetry" class="telemetry-bar">Waiting for first WASM frame...</div>
  <details><summary>What does one run include?</summary>
    <p>The two blend paths alternate starting order after each successful run. Scalar B repeats the scalar path when SIMD128 is off. Each bar shows the median of the last 12 valid runs or all available runs if fewer. For even counts the middle two values are averaged.</p>
    <p>Failed timings and different final frame hashes are excluded. Save JSON exports the retained samples and summary locally. Reloading or changing modules clears the series.</p>
    <p>Blending averages ten passes over 518,400 pixels after a warmup. Layout resizes a tree of 1,051 nodes between two widths. The 200,000-row list repeats the same 4,000 scroll offsets 64 times under one timer. Each seek includes a visible range query. The offset domain covers the first 4 million pixels of a 5.6 million pixel list. Setup and painting are excluded.</p>
    <p>The dashboard timer includes reset, creating an 800 × 500 window, 40 frame steps including idle work, hashing the final image and destroying the window. The 32-bit hash helps detect output changes. These timings exclude presenting the image on a display.</p>
  </details>
</section>

"""
    sections["web"] += """
<figure class="wasm-plot">
  <figcaption><span>Historical · 29e9860</span><strong>40 dashboard frames</strong></figcaption>
  <div class="plot-key">Lower is faster · 0–400 ms</div>
  <div class="plot-group">
    <div class="plot-name">Scalar<b>1.31× speedup</b></div>
    <div class="plot-row"><span>Baseline</span><svg aria-hidden="true" width="100%" height="10"><rect width="83.735%" height="10" rx="3"/></svg><span>334.94 ms</span></div>
    <div class="plot-row"><span>Updated</span><svg aria-hidden="true" width="100%" height="10"><rect width="63.927%" height="10" rx="3"/></svg><span>255.71 ms</span></div>
  </div>
  <div class="plot-group">
    <div class="plot-name">SIMD128<b>1.48× speedup</b></div>
    <div class="plot-row"><span>Baseline</span><svg aria-hidden="true" width="100%" height="10"><rect width="39.592%" height="10" rx="3"/></svg><span>158.37 ms</span></div>
    <div class="plot-row"><span>Updated</span><svg aria-hidden="true" width="100%" height="10"><rect width="26.814%" height="10" rx="3"/></svg><span>107.26 ms</span></div>
  </div>
  <details><summary>Measurement method</summary><p>Compared with d30580f on one AMD EPYC 9V74 CPU thread using Clang 19.1.7 (-O3) and Node.js 24.22.3. Twelve alternating pairs after two warm-ups. Both modules passed the self-test. All 40 samples of sidebar width, opacity and bar height matched, as did the final framebuffer hash. Timing includes dashboard initialization and the final hash.</p></details>
</figure>
"""
    perf_body = """<h2 id="rust-kernels">Earlier experiment · Standalone Rust kernels</h2>
<p>Eight rounds on one AMD EPYC 9V74 CPU thread. Each value is the median of eight round medians. Lower times are better. The last column counts rounds where GPUI-C was faster.</p>
<table class="data-tbl native-times">
  <thead><tr><th>Workload</th><th>GPUI-C (µs)</th><th>Rust (µs)</th><th>Rust / C</th><th>C wins</th></tr></thead>
  <tbody>
"""
    for row in native_results(root):
        perf_body += "<tr>" + "".join(f"<td>{html.escape(cell)}</td>" for cell in row) + "</tr>\n"
    perf_body += """
  </tbody>
</table>
<p class="callout">These standalone Rust kernels model GPUI workloads. They measure different implementations, including different data structures and cache strategies. They cannot predict Zed application performance.</p>
<p>GCC 14.2 used the release-native preset with loop unrolling. Rust 1.101 used native CPU targeting and fat LTO. Both used optimization level 3. The two languages ran first in alternating rounds.</p>
<p>The arena tests use the checked inline allocator. UTF-8, blending and hit testing use AVX-512. The resize test alternates viewport widths after warm-up. GPUI-C reuses unchanged child constraints while the Rust tree recomputes all nodes. Row height changes compare Fenwick updates with rewriting the suffix of a prefix array.</p>
"""
    sections["cpu"] += perf_body
    sections["kit"] = '<p><a href="../ui/">Explore UI Kit components</a></p>' + kit_metrics
    for ext in ("css", "js"):
        shutil.copyfile(Path(root) / f"scripts/report_finder.{ext}", Path(out_dir) / f"performance/finder.{ext}")
    perf_body = performance_page.render(sections, performance_charts.charts(root))
    write_file(
        os.path.join(out_dir, "performance", "index.html"),
        page_shell("Performance Lab", "Direct GPUI-C vs Zed GPUI 0.3.0 CPU measurements and live WASM tests", "performance/", base_path, components, rev, version, perf_body, {"scene_id": 5, "width": 760, "height": 220}),
    )
    all_urls.append(f"https://olgunozoktas.github.io{base_path}performance/")

    # 5. API, ABI, Security & Deployment Runbook
    api_body = """
<h1>C API &amp; web ABI</h1>
<p class="lead">Start with a <a href="#native-api">native window</a> or a <a href="#web-abi">browser canvas</a>. Both examples render locally.</p>

<h2 id="native-api">Render a control in C</h2>
<p>After <a href="../index.html#install">installing GPUI-C</a>, save this as <code>main.c</code> in a separate directory. The render callback draws a button with stable ID 1. The theme must outlive the callback.</p>
<div class="code-head"><span>main.c</span><button type="button" class="btn-ghost" data-copy-target="native-source">Copy C</button></div>
<pre id="native-source"><code>#include &lt;gpui/gpui.h&gt;

static void paint(gpui_window_t *win, void *theme) {
    gpui_widget_ctx_t ctx = { .win = win, .theme = theme };
    gpui_rect_f_t bounds = { 20, 20, 120, 36 };
    (void)gpui_kit_button(&amp;ctx, 1, bounds, "Run", GPUI_BTN_PRIMARY, false);
}

int main(void) {
    gpui_app_config_t config = gpui_app_config_default();
    gpui_app_t *app = gpui_app_create(&amp;config);
    if (!app) return 1;

    gpui_window_desc_t desc = {
        .title = "Example", .width = 160, .height = 76,
        .scale_factor = 1, .target_hz = 60, .platform = GPUI_PLATFORM_HEADLESS
    };
    gpui_window_t *win = gpui_window_create(app, &amp;desc);
    int result = 1;
    if (win) {
        gpui_theme_t theme = gpui_kit_theme_dark();
        gpui_window_set_render_cb(win, paint, &amp;theme);
        bool rendered = false;
        if (gpui_window_step_frame(win, theme.bg_canvas, &amp;rendered) == GPUI_OK &amp;&amp; rendered)
            result = gpui_renderer_save_png(gpui_window_renderer(win), "button.png") != GPUI_OK;
        gpui_window_destroy(win);
    }
    gpui_app_destroy(app);
    return result;
}</code></pre>
<p>Place this build file beside <code>main.c</code>. Point CMake at the absolute installation prefix from the previous step.</p>
<div class="code-head"><span>CMakeLists.txt</span><button type="button" class="btn-ghost" data-copy-target="native-cmake">Copy CMake</button></div>
<pre id="native-cmake"><code>cmake_minimum_required(VERSION 3.25)
project(button C)
find_package(gpui-c CONFIG REQUIRED)
add_executable(button main.c)
target_link_libraries(button PRIVATE gpui::gpui_c)</code></pre>
<pre><code>cmake -S . -B build -DCMAKE_PREFIX_PATH=/path/to/gpui-c/build/local
cmake --build build
./build/button</code></pre>
<p>Open <code>button.png</code> to see the frame. For interactive state and lookup rules, see <a href="../agent-id/">native IDs</a>.</p>

<h2 id="web-abi">Mount a scene in the browser</h2>
<p>With Clang and wasm-ld installed, build both variants from the repository root. The loader selects SIMD128 when the browser supports it.</p>
<pre><code>cmake --preset web-scalar
cmake --build --preset web-scalar
cmake --preset web-simd128
cmake --build --preset web-simd128
cmake --build --preset web-scalar --target web_package
cmake --build --preset web-scalar --target web_verify</code></pre>
<h3 id="web-revision">Updating an existing build</h3>
<p>After switching commits, run both build commands again before packaging.
The build checks the current commit each time and links each module again when
the revision changes. Running only the configuration step leaves the existing
module and its metadata untouched.</p>
<p>If packaging reports a stale revision or two different revisions, rebuild both
variants from the same checkout. Use the <code>-gsap</code> presets together
when enabling animation. Source archives without Git metadata record
<code>unknown</code>. Local edits add <code>-dirty</code> to the package revision.</p>
<p>To check an older release, run <code>web_verify</code> on the existing
distribution. It checks the recorded revisions, digests and WebAssembly
interfaces without comparing the release to your current checkout.
These checks do not authenticate the publisher.</p>
<p>Copy <code>dist/web</code> into your site's root as <code>web/</code>. Add <code>&lt;canvas id="demo"&gt;&lt;/canvas&gt;</code> to the root page and load this JavaScript as a module over HTTPS or localhost.</p>
<div class="code-head"><span>demo.js</span><button type="button" class="btn-ghost" data-copy-target="web-source">Copy JavaScript</button></div>
<pre id="web-source"><code>import { loadGpuiWasmModule } from "./web/gpui-c.js"
const runtime = await loadGpuiWasmModule({ baseDir: "./web" })
const scene = runtime.mountCanvas(document.querySelector("#demo"), {
  sceneId: 0, width: 800, height: 460
})
// Call scene.destroy() before removing the canvas.</code></pre>

<h2>WebAssembly ABI v2 Contract</h2>
<table class="data-tbl">
  <thead><tr><th>Export</th><th>Signature</th><th>Ownership / Guarantee</th></tr></thead>
  <tbody>
    <tr><td><code>gpui_web_abi_version</code></td><td><code>() -&gt; u32</code></td><td>Returns <code>2</code>; host aborts on mismatch.</td></tr>
    <tr><td><code>gpui_web_create</code></td><td><code>(w, h, dpr) -&gt; u32 handle</code></td><td>Generation-tagged multi-instance handle (up to 8 concurrent canvases).</td></tr>
    <tr><td><code>gpui_web_create_scene</code></td><td><code>(w, h, dpr, scene_id) -&gt; u32 handle</code></td><td>Optional ABI 2 export. Starts the clock at zero and selects the scene. Call step before reading the framebuffer or switching scenes. Until the first paint, framebuffer getters return zero. Diagnostics (5) needs previous-frame statistics and keeps the initial gallery paint. Older modules use create followed by select_scene. <a href="../performance/#scene-mount">Mount measurements</a></td></tr>
    <tr><td><code>gpui_web_frame_count</code></td><td><code>(handle) -&gt; u32</code></td><td>Optional. Low 32 bits of successful submitted frames, zero for invalid handles. Counts software frames before browser presentation.</td></tr>
    <tr><td><code>gpui_web_step</code></td><td><code>(handle, now_ms) -&gt; i32</code></td><td>Bit 0 = rendered, Bit 1 = needs_next_frame. Returns 0 when idle (no rAF loop).</td></tr>
    <tr><td><code>gpui_web_fb_ptr</code></td><td><code>(handle) -&gt; u32 offset</code></td><td>Borrowed RGBA8 linear-memory span; recreate TypedArray view after memory.grow.</td></tr>
    <tr><td><code>gpui_web_destroy</code></td><td><code>(handle) -&gt; void</code></td><td>Deterministically frees window, app, GSAP-C arena, and invalidates handle.</td></tr>
  </tbody>
</table>

<h2>Strict Self-Hosting HTTP Headers</h2>
<pre><code>Content-Security-Policy: default-src 'self'; script-src 'self' 'wasm-unsafe-eval'; style-src 'self'; img-src 'self' data:; connect-src 'self'; font-src 'self'; object-src 'none'; base-uri 'self'; frame-ancestors 'none'
X-Content-Type-Options: nosniff
Referrer-Policy: no-referrer
Cache-Control: public, max-age=31536000, immutable  # for content-hashed assets</code></pre>
<p>Note: GitHub Pages does not allow arbitrary HTTP response headers; this site enforces supported directives via an early <code>&lt;meta http-equiv="Content-Security-Policy"&gt;</code> tag and requires zero COOP/COEP or SharedArrayBuffer headers.</p>

<h2>Local and Docker checks</h2>
<pre><code># 1. Inspect host build vs. execution capabilities
./tools/doctor.sh                      # Linux / macOS
pwsh -File ./tools/doctor.ps1          # Windows x64 / ARM64

# 2. Native &amp; Docker verification (produces redacted artifacts/&lt;rev&gt;/&lt;target&gt;/&lt;arch&gt;/&lt;run-id&gt;/result.json)
./tools/verify.sh linux
./tools/verify.sh docker
docker compose build native-test desktop-test arm64-test web-test preview
docker compose run --rm native-test
docker compose run --rm desktop-test   # Isolated Xvfb X11 + Headless Weston Wayland
docker compose run --rm arm64-test     # Linux ARM64 + NEON (labeled QEMU user-mode)
docker compose run --rm web-test       # Node-free Scalar+SIMD128 WASM + Pages

# 3. Preview locally under the real GitHub Pages prefix (/gpui-c/)
docker compose up preview              # http://127.0.0.1:8787/gpui-c/</code></pre>

<h2 id="targets">Platform verification</h2>
<p class="callout">Tracks exact observed stage status (<code>passed</code> vs. <code>blocked</code> awaiting native hardware). Docker validates Linux/ARM64/X11/Wayland/WASM/Android-NDK builds; Windows Win32 execution requires native Windows, and Apple targets require macOS + Xcode.</p>
<table class="data-tbl">
  <thead><tr><th>Target</th><th>Arch</th><th>Compile &amp; Link</th><th>Execute / GUI</th><th>Next Local Command</th></tr></thead>
  <tbody>
    <tr><td>Linux Native (X11 + Wayland)</td><td><code>x86_64</code></td><td>passed (GSAP ON/OFF)</td><td>passed (13/13 CTest, Xvfb X11, Headless Weston Wayland, Docker)</td><td><code>./tools/verify.sh linux</code></td></tr>
    <tr><td>Linux ARM64 + NEON</td><td><code>aarch64</code></td><td>passed (NEON verified via objdump)</td><td>passed (labeled QEMU user-mode + Docker <code>arm64-test</code>; physical hardware profiling pending)</td><td><code>docker compose run --rm arm64-test</code></td></tr>
    <tr><td>Windows Desktop (Win32)</td><td><code>x86_64</code> / <code>arm64</code></td><td>passed x64 PE32+ (MinGW-w64); ARM64 pending Windows SDK</td><td>x64 account fixture passed under Wine. Native sign-off blocked (requires native Windows x64 &amp; ARM64 hosts)</td><td><code>pwsh -File ./tools/verify.ps1 -Target windows -Arch x64</code></td></tr>
    <tr><td>macOS (AppKit Universal 2)</td><td><code>arm64</code> / <code>x86_64</code></td><td>blocked (requires macOS + Xcode SDK)</td><td>blocked (requires Apple Silicon / Intel Mac)</td><td><code>./tools/verify.sh macos</code></td></tr>
    <tr><td>Android (NDK + 16 KB ELF)</td><td><code>arm64-v8a</code> / <code>x86_64</code></td><td>passed (NDK r27c, API 35, APK and 16 KB alignment)</td><td>pending device or emulator</td><td><code>ports/android/build_local.sh</code></td></tr>
    <tr><td>iOS &amp; iPadOS (UIKit XCFramework)</td><td><code>arm64</code> / sim</td><td>passed (Xcode 16.4 and 26.6, GSAP off)</td><td>iPhone and iPad account checks passed on arm64 and x86_64 Simulator. Hardware pending.</td><td><code>bash ports/ios/run_account.sh booted smoke</code></td></tr>
    <tr><td>Browser WebAssembly</td><td><code>wasm32</code> Scalar + SIMD128</td><td>passed (Node-free, 2-dir reproducible)</td><td>passed (Chromium SIMD128 3.13&times; blend, bit-exact parity; Firefox/Safari skipped)</td><td><code>docker compose run --rm web-test</code></td></tr>
  </tbody>
</table>
"""
    write_file(
        os.path.join(out_dir, "api", "index.html"),
        page_shell("C API & web ABI", "Render a control with the GPUI-C C API or mount a WebAssembly scene in a browser", "api/", base_path, components, rev, version, api_body, {"scene_id": -1}),
    )
    all_urls.append(f"https://olgunozoktas.github.io{base_path}api/")

    # 6. Per-component pages (100% of catalog.json!)
    for idx, c in enumerate(components):
        prev_c = components[idx - 1] if idx > 0 else None
        next_c = components[idx + 1] if idx + 1 < len(components) else None
        rp = rel_prefix(c["route"])
        body = render_component_page(c, prev_c, next_c, rp, field_captures)
        if c["id"] == "text-engine":
            target = Path(out_dir) / c["route"]
            target.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(Path(root) / "reports/benchmarks/portable-font.json", target / "portable-font.json")
            shutil.copyfile(Path(root) / "src/text/ui_font.OFL.txt", target / "ui_font.OFL.txt")
        if c["id"] == "field":
            target = Path(out_dir) / c["route"]
            target.mkdir(parents=True, exist_ok=True)
            for ext in ("css", "js"):
                shutil.copyfile(Path(root) / f"scripts/field_views.{ext}", target / f"views.{ext}")
            for view in ("desktop", "compact", "portable", "wayland", "win32", "win32-legacy", "short", "landscape", "low"):
                shutil.copyfile(Path(root) / f"docs/account-{view}.png", target / f"{view}.png")
            shutil.copyfile(Path(root) / "reports/benchmarks/native-account-edit.json", target / "edits.json")
            shutil.copyfile(Path(root) / "ports/android/README.md", target / "android-guide.txt")
            shutil.copyfile(Path(root) / "reports/benchmarks/android-account.json", target / "android-account.json")
            shutil.copyfile(Path(root) / "reports/benchmarks/macos-events.json", target / "macos-events.json")
            shutil.copyfile(Path(root) / "reports/benchmarks/account-viewport.json", target / "viewports.json")
            shutil.copyfile(Path(root) / "reports/benchmarks/win32-account.json", target / "win32.json")
            shutil.copyfile(Path(root) / "reports/benchmarks/wayland-account.json", target / "wayland.json")
            shutil.copyfile(Path(root) / "reports/benchmarks/native-account.json", target / "samples.json")
        write_file(
            os.path.join(out_dir, c["route"], "index.html"),
            page_shell(
                c["name"],
                c["summary"],
                c["route"],
                base_path,
                components,
                rev,
                version,
                body,
                {"scene_id": c["scene_id"], "component_id": c["id"], "width": 760, "height": 320},
            ),
        )
        all_urls.append(f"https://olgunozoktas.github.io{base_path}{c['route']}")

    # 7. Useful 404 page
    def recovery_link(key, path, label, icon):
        return (f'<a href="{path}" data-gpui-id="recovery-{key}" data-gpui-component="link" '
                'data-gpui-action="navigate" data-gpui-part="control" '
                """data-gpui-actions='["navigate"]' data-gpui-state='{"disabled":false}'>"""
                f'{platforms.icon(icon)}{label}</a>')

    nf_body = f"""
<section class="recovery">
  <span class="release-stage">404</span>
  <h1>Page not found</h1>
  <p class="lead">The page may have moved. Choose a starting point below to continue.</p>
  <nav class="os-links" aria-label="Documentation shortcuts">
    {recovery_link("home", "./", "Get started", "start")}
    {recovery_link("api", "api/", "C API &amp; web ABI", "api")}
    {recovery_link("web", "showcase/", "Web examples", "web")}
    {recovery_link("platforms", "index.html#platforms", "Platform support", "matrix")}
  </nav>
</section>
"""
    write_file(
        os.path.join(out_dir, "404.html"),
        page_shell("Not Found", "Page not found", "404.html", base_path, components, rev, version, nf_body, {"scene_id": -1}),
    )

    # 8. Sitemap XML
    from export_kit import GROUPS, export
    all_urls.extend(f"https://olgunozoktas.github.io{base_path}ui/{name}" for name in
                    ["", *(key + ".html" for key in GROUPS)])
    sm_entries = "\n".join(f"  <url><loc>{html.escape(u)}</loc></url>" for u in all_urls)
    write_file(
        os.path.join(out_dir, "sitemap.xml"),
        f'<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n{sm_entries}\n</urlset>\n',
    )

    # Bind entry assets to this generated release. HTML still requires a trusted origin.
    import base64
    import hashlib
    import re
    site = Path(out_dir)
    pins = {kind:web_man[kind]["sha256"] for kind in ("scalar", "simd128")}
    loader_version = hashlib.sha384((site / "wasm/gpui-c.js").read_bytes()).hexdigest()[:24]
    for js in [site / "assets/docs-app.js", site / "ui-kit/demo.js", site / "performance/pairs.js"]:
        source = js.read_text().replace("../wasm/gpui-c.js", f"../wasm/gpui-c.js?v={loader_version}")
        js.write_text(source.replace("await loadGpuiWasmModule({", "await loadGpuiWasmModule({trustedSha256:" + json.dumps(pins) + ","))
    import kit_modules
    kit_modules.publish(site / "ui-kit", site / "ui-kit/modules", [
        (site / "ui-kit/demo.js", "./", "./modules/"),
        (site / "assets/docs-app.js", "../ui-kit/", "../ui-kit/modules/"),
        (site / "showcase/scenes.js", "../ui-kit/", "../ui-kit/modules/"),
        (site / "performance/finder.js", "../ui-kit/", "../ui-kit/modules/"),
        (site / "performance/live.js", "../ui-kit/", "../ui-kit/modules/"),
    ])
    live = site / "performance/live.js"
    worker_version = hashlib.sha256((site / "performance/pairs.js").read_bytes()).hexdigest()[:24]
    live.write_text(live.read_text().replace("./pairs.js", f"./pairs.js?v={worker_version}"))
    public_hashes = {name:hashlib.sha256((site / "ui-kit" / name).read_bytes()).hexdigest() for name in kit_public}
    write_file(os.path.join(out_dir, "ui-kit", "sha256.json"), json.dumps(public_hashes, indent=2))
    for page in site.rglob("*.html"):
        def sri(match):
            asset = (page.parent / match[2]).resolve()
            if not asset.is_relative_to(site.resolve()):
                raise ValueError("Entry asset outside site")
            # A new SRI pin must never reuse an older browser cache entry.
            raw = hashlib.sha384(asset.read_bytes()).digest()
            digest = base64.b64encode(raw).decode()
            return match[1] + match[2] + "?v=" + raw.hex()[:24] + '" integrity="sha384-' + digest + '"'
        page.write_text(re.sub(r'(<(?:script(?: type="module")? src|link rel="(?:stylesheet|modulepreload)" href)=")([^"]+)"', sri, page.read_text()))
    # The kit has its own CSP and entry digests, identical to branch docs/.
    import tempfile
    with tempfile.TemporaryDirectory() as tmp:
        source = Path(tmp) / "kit"
        export(source)
        shutil.copytree(source / "docs", site / "ui", dirs_exist_ok=True)
    return len(all_urls)


if __name__ == "__main__":
    main()
