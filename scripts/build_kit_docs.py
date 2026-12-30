"""Portable UI Kit documentation and deterministic offline examples."""
import base64
import json
import hashlib
from html import escape as esc
from pathlib import Path
import shutil
import zipfile

from kit_examples import EXAMPLES
import kit_modules
from kit_registry import COMPONENTS

ASSETS = Path(__file__).resolve().parents[1] / "docs/kit-site"
POLICY = ("default-src 'none'; script-src 'self'; style-src 'self'; img-src 'self' data:; "
          "connect-src 'none'; base-uri 'none'; form-action 'none'; object-src 'none'")
ICONS = {
    "rating":"M12 3l3 6 6.5 1-4.8 4.7 1.2 6.4-5.9-3.2-5.9 3.2 1.2-6.4L2.5 10 9 9Z",
    "range-slider":"M3 8h3m5 0h10M3 16h10m5 0h3M6 8a2.5 2.5 0 1 0 5 0 2.5 2.5 0 1 0-5 0M13 16a2.5 2.5 0 1 0 5 0 2.5 2.5 0 1 0-5 0",
    "otp-input":"M2 5h20v14H2zM6 11v2M10 11v2M14 11v2M18 11v2",
    "dismiss":"M5 5l14 14M19 5 5 19",
    "menu":"M3 6h18M3 12h18M3 18h18",
    "search":"M17 10a7 7 0 1 1-14 0 7 7 0 0 1 14 0M15 15l6 6",
    "theme":"M20 15A9 9 0 0 1 9 3a9 9 0 1 0 11 12Z",
    "download":"M12 3v12m-5-5 5 5 5-5M4 16v4h16v-4",
    "copy":"M9 9h11v12H9zM15 6V3H4v12h2",
    "arrow":"M5 12h14m-6-6 6 6-6 6",
    "account":"M16 8a4 4 0 1 1-8 0 4 4 0 1 1 8 0M4 21a8 7 0 0 1 16 0",
    "app-shell":"M3 4h18v16H3zM9 4v16M9 9h12",
    "split-layout":"M3 4h18v16H3zM12 4v16",
    "projects":"M3 3h7v7H3zM14 3h7v7h-7zM3 14h7v7H3zM14 14h7v7h-7z",
    "inbox":"M4 14h5l2 3h2l2-3h5M4 14l3-9h10l3 9v6H4z",
    "tasks":"M4 4h4v14H4zM10 4h4v8h-4zM16 4h4v16h-4z",
    "directory":"M3 4h18v16H3zM3 9h18M3 14h18M9 9v11",
    "invitations":"M3 5h18v14H3zM3 6l9 7 9-7",
    "combobox":"M3 4h18v8H3zM15 7l2 2 2-2M6 16h12M6 20h8",
    "date-range-picker":"M3 5h18v16H3zM8 3v5M16 3v5M3 11h18M8 16h8",
    "settings":"M3 7h4m5 0h9M3 17h10m5 0h3M7 5h5v4H7zM13 15h5v4h-5z",
    "index":"M4 4h16v16H4zM4 10h16M10 10v10",
}


def icon(name):
    return f'<svg viewBox="0 0 24 24" aria-hidden="true"><path d="{ICONS[name]}"/></svg>'


def archive(path, files):
    with zipfile.ZipFile(path, "w") as output:
        for name, body in sorted(files.items()):
            info = zipfile.ZipInfo(name)
            info.external_attr = 0o100644 << 16
            output.writestr(info, body, compress_type=zipfile.ZIP_DEFLATED)


def discovery(slug):
    entry = COMPONENTS[slug]
    rows = [("Module", entry["module"]), ("Mount", entry["mount"]),
            ("Methods", ", ".join(entry["methods"]))]
    if entry["requiredOptions"]:
        rows.append(("Required options", ", ".join(entry["requiredOptions"])))
    for method, option in entry["conditionalMethods"].items():
        rows.append(("Optional method", f"{method} when mounted with {option}"))
    if "errors" in entry["methods"]:
        rows.append(("Error on an invalid field", "data-gpui-error"))
    for view, info in entry["views"].items():
        rows.append(("View", view))
        for field, codes in info["errors"].items():
            rows.append((field + " errors", ", ".join(codes)))
    return "".join(f"<dt>{esc(key)}</dt><dd><code>{esc(value)}</code></dd>" for key, value in rows)


def page(out, slug, groups):
    example = EXAMPLES.get(slug)
    title = example["title"] if example else "Overview"

    def asset(name):
        data = (out / name).read_bytes()
        digest = base64.b64encode(hashlib.sha384(data).digest()).decode()
        version = hashlib.sha256(data).hexdigest()[:24]
        spec = f'"{name}?v={version}" integrity="sha384-{digest}"'
        if name.endswith(".css"):
            return f'<link rel="stylesheet" href={spec}>'
        if name == "theme.js":
            return f'<script src={spec}></script>'
        return f'<script type="module" src={spec}></script>'

    def link(key, label, category=None):
        current = ' aria-current="page"' if key == slug else ''
        text = f'<span>{esc(label)}</span> <small>{esc(category)}</small>' if category else esc(label)
        return f'<a data-gpui-key="{key}" href="{key}.html"{current}>{icon(key)}{text}</a>'

    nav = '<p>Get started</p>' + link("index", "Overview")
    nav += f'<a data-gpui-key="install" href="index.html#install">{icon("download")}Installation</a>'
    for category in ("Layout", "Workspace", "Forms"):
        nav += f'<p>{category}</p>'
        nav += "".join(link(k,v["title"]) for k,v in EXAMPLES.items() if v["category"] == category)
    results = "".join(link(k, v["title"], v["category"]) for k, v in EXAMPLES.items())
    styles = ["src/" + f for f in groups.get(slug, []) if f.endswith(".css")]
    assets = "".join(asset(f) for f in ["theme.js", "docs.css", *styles, "docs.js"])
    if example:
        assets += asset(slug + ".js")
        files = "".join(f'<a data-gpui-key="source-{f.replace(".", "-")}" class="file" data-gpui-action="download" download href="src/{f}">{f} {icon("download")}</a>'
                        for f in groups[slug])
        rows = "".join(f'<dt>{esc(k)}</dt><dd>{esc(v)}</dd>' for k,v in example["api"])
        size = sum((out / "src" / f).stat().st_size for f in groups[slug])
        body = f"""
<p class="crumb">{esc(example["category"])} / Component</p>
<h1>{esc(title)}</h1><p class="intro">{esc(example["description"])}</p>
<div class="switcher">
<button id="show-preview" aria-pressed="true" aria-controls="preview">Preview</button>
<button id="show-code" aria-pressed="false" aria-controls="source-code">Code</button>
<button id="copy-code">{icon("copy")}Copy JS</button></div>
<div class="stage"><div class="gk" id="preview" data-mode="dark"></div>
<pre hidden tabindex="0" id="source-code" aria-label="JavaScript example"><code>{esc(example["code"])}</code></pre></div>
<h2 id="install">Installation</h2>
<p>Extract the example and serve it over local HTTP. To use your own page, copy the files below
into <code>src/</code>. Load the stylesheets in order and run the example as a module.</p>
<div class="files">{files}</div>
<div class="download"><a data-gpui-key="example-{slug}" class="solid" data-gpui-action="download" download href="{slug}.zip">{icon("download")}Download example</a>
<span class="size">{size:,} bytes of component source</span></div>
<h2>Host element</h2><pre><code>&lt;div id="preview" class="gk"&gt;&lt;/div&gt;</code></pre>
<h2>API reference</h2><dl>{rows}</dl>
<h2 id="agents">Agent controls</h2><p>{esc(example["agents"])}</p>
<dl>{discovery(slug)}</dl>
<p class="verification"><a data-gpui-key="registry" href="src/registry.json">Component registry</a> ·
<code>agents.components["{slug}"]</code></p>
<p>Inspect <code>data-gpui-id</code>, <code>data-gpui-actions</code> and
<code>data-gpui-state</code> on each control. Respect disabled and hidden states.</p>"""
    else:
        platforms = json.loads((out / "src/registry.json").read_text())["platforms"]
        cards = "".join(f'<a data-gpui-key="{key}" class="card" href="{key}.html"><span>{icon(key)}</span>'
                        f'<strong>{esc(v["title"])}</strong>{icon("arrow")}<p>{esc(v["description"])}</p></a>'
                        for key,v in EXAMPLES.items())
        body = f"""
<div class="hero"><div><p class="crumb">Browser components · Alpha</p>
<h1>GPUI-C UI Kit</h1>
<p class="intro">Try a component, copy its source and make it yours. Plain HTML, CSS and JavaScript with built-in agent controls.</p>
<div class="actions"><a data-gpui-key="browse" href="#components" class="solid">Browse components {icon("arrow")}</a>
<a data-gpui-key="archive" href="source.zip" data-gpui-action="download" download class="outline">{icon("download")}Source</a></div></div>
<img src="layers.svg" alt="" width="240" height="218"></div>
<h2 id="components">Components <small>{len(groups)}</small></h2>
<div class="cards">{cards}</div>
<h2 id="install">Installation</h2>
<ol><li>Open a component and download its runnable example. Each archive includes the license,
a host page and the files that component uses.</li>
<li>Extract the archive and run the following command in its directory.</li></ol>
<pre><code>python3 -m http.server 8000 --bind 127.0.0.1</code></pre>
<p>Open <code>http://127.0.0.1:8000/</code> in a browser. Edit <code>example.js</code> to
adapt the component. No package installation or WASM runtime is required.</p>
<h2 id="agents">Agent discovery</h2>
<p class="verification">Read the <a data-gpui-key="agent-registry" href="src/registry.json">JSON registry</a> to discover
modules, required options, methods and validation codes without running examples.
Check <code>agents.version</code> for version 1. Match a view to its scoped
<code>data-gpui-component</code> and a field to <code>data-gpui-part</code>.
Use the live control ID for inspection.</p>
<p>Choose a target in <code>platforms</code> version 1.
Browse {len(platforms["gallery"])} gallery examples,
{len(platforms["wasm"]["scenes"])} WASM scenes and
{len(platforms["native"]["components"])} native C entries.
Only examples with a <code>group</code> have standalone recipes.
Check build flags and live actions before using native controls.</p>
<h2>Verify the source</h2>
<p class="verification">The <a data-gpui-key="archive" href="source.zip" data-gpui-action="download" download>source archive</a> includes a
<a data-gpui-key="registry" href="src/registry.json">file registry</a> and checksums. Compare with a trusted
revision before using it. Run <code>sha256sum -c SHA256SUMS</code> inside the extracted folder.</p>"""
    return f"""<!doctype html>
<html lang="en" data-theme="dark"><head><meta charset="utf-8">
<meta http-equiv="Content-Security-Policy" content="{POLICY}">
<meta name="viewport" content="width=device-width, initial-scale=1">
<link rel="icon" href="mark.svg" type="image/svg+xml">
<link rel="describedby" type="application/json" href="src/registry.json">
<title>{esc(title)} · GPUI-C UI Kit</title>{assets}</head>
<body><header class="mast"><div class="mast-inner">
<button id="menu" aria-controls="sidebar" aria-expanded="false" aria-label="Toggle navigation">{icon("menu")}{icon("dismiss")}</button>
<a data-gpui-key="home" class="brand" href="index.html"><i aria-hidden="true"></i>GPUI-C <b>UI Kit</b></a>
<button id="search" aria-haspopup="dialog" aria-controls="finder" aria-label="Search components">{icon("search")}<span>Search components</span><kbd>/</kbd></button>
<a data-gpui-key="core" class="core" href="https://olgunozoktas.github.io/gpui-c/">Core docs ↗</a>
<button id="theme" data-gpui-id="docs-mast-theme-button-1" data-gpui-action="activate" data-gpui-actions='[&quot;activate&quot;]' aria-label="Toggle theme" aria-pressed="false">{icon("theme")}</button></div></header>
<div class="layout"><button type="button" id="dismiss-menu" aria-label="Close navigation" aria-controls="sidebar"
tabindex="-1" hidden data-gpui-id="docs-dismiss-menu" data-gpui-action="dismiss"></button>
<nav id="sidebar" aria-label="Components">{nav}
<a data-gpui-key="core" class="mobile-core" href="https://olgunozoktas.github.io/gpui-c/">Core docs ↗</a></nav>
<main>{body}<footer>GPUI-C UI Kit · Alpha · <a data-gpui-key="license" href="src/LICENSE">Apache 2.0</a></footer></main></div>
<dialog id="finder" aria-label="Search components"><div><input type="search" autocomplete="off"
aria-label="Search components" placeholder="Find a component"><button id="close" aria-label="Close">×</button></div>
<p role="status"></p><nav aria-label="Search results">{results}</nav></dialog>
</body></html>"""


def build(source, groups):
    if set(EXAMPLES) != set(groups):
        raise ValueError("Every component group needs a dedicated preview")
    out = source / "docs"
    src = out / "src"
    src.mkdir(parents=True)
    files = {f.name:f.read_bytes() for f in source.iterdir() if f.is_file()}
    archive(out / "source.zip", files)
    for name, data in files.items():
        (src / name).write_bytes(data)
    for name in ("theme.js", "docs.css", "docs.js", "layers.svg", "mark.svg"):
        shutil.copyfile(ASSETS / name, out / name)
    (out / ".nojekyll").touch()
    for key, example in EXAMPLES.items():
        code = example["code"].encode()
        (out / (key + ".js")).write_bytes(code)
        subset = {"src/" + name:files[name] for name in groups[key]}
        links = "".join(f'<link rel="stylesheet" href="{path}">' for path in subset if path.endswith(".css"))
        html = (f'<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" '
                f'content="width=device-width, initial-scale=1"><title>{esc(example["title"])}</title>'
                f'{links}<div class="gk" id="preview"></div><script type="module" src="example.js"></script></html>')
        archive(out / (key + ".zip"), {**subset, "example.js":code, "index.html":html.encode(),
                                      "LICENSE":files["LICENSE"]})
    kit_modules.publish(src, out / "modules", [(out / (key + ".js"), "./src/", "./modules/")
                              for key in ("docs", *groups)])
    for slug in ["index", *groups]:
        (out / (slug + ".html")).write_text(page(out, slug, groups))
    manifest = "".join(
        f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.relative_to(out).as_posix()}\n"
        for path in sorted(out.rglob("*")) if path.is_file()
    )
    (out / "SHA256SUMS").write_text(manifest)
