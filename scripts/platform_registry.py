"""Build static discovery from reviewed files, never from live user controls."""
import json
import re

from component_contract import ROOT, contracts


def declarations(header):
    if not re.fullmatch(r"include/gpui/[a-z0-9_]+\.h", header):
        raise ValueError(header)
    return re.sub(r"/\*.*?\*/|//[^\n]*", "", (ROOT / header).read_text(), flags=re.S)


def native_agent():
    header = "include/gpui/agent.h"
    source = declarations(header)
    functions = re.findall(r"\b(gpui_window_agent_\w+)\s*\(", source)
    actions = {key:int(value) for key, value in
               re.findall(r"\b(GPUI_AGENT_[A-Z_]+)\s*=\s*(\d+)U", source)}
    if (not functions or len(set(functions)) != len(functions)
            or not actions or len(set(actions.values())) != len(actions)
            or any(not n or n & (n - 1) for n in actions.values())
            or not re.search(r"gpui_window_agent_find\([^)]*uint64_t id\)", source)):
        raise ValueError("Review native agent contract")
    return dict(header=header, idType="uint64_t", functions=functions, actions=actions)


def gallery_entries(components, files, examples):
    views = {}
    for group, info in components.items():
        for view in info["views"]:
            if view in views or examples.get(view, "") + ".js" != info["module"]:
                raise ValueError(f"Missing or ambiguous portable view {view}")
            views[view] = group
    gallery = {}
    for slug, stem in examples.items():
        module = stem + (".css" if stem == "layout" else ".js")
        if not re.fullmatch("[a-z][a-z0-9-]*", slug) or module not in files:
            raise ValueError(f"Unknown gallery entry {slug}")
        gallery[slug] = dict(module=module, route="ui-kit/#example-" + slug, group=views.get(slug))
    return gallery


def platform_registry(agents, files):
    examples = json.loads((ROOT / "docs/component-map.json").read_text())["browser_examples"]
    gallery = gallery_entries(agents["components"], files, examples)
    catalog = json.loads((ROOT / "docs/catalog.json").read_text())["components"]
    definitions = contracts(catalog)
    native, scenes = {}, {}
    for item in catalog:
        slug, route = item["id"], item["route"]
        if slug in native or not re.fullmatch("[a-z][a-z0-9-]*", slug) or route != f"components/{slug}/":
            raise ValueError(f"Invalid catalog entry {slug}")
        headers = {}
        for symbol in item["symbols"]:
            header = "include/gpui/app.h" if symbol == "gpui_window_paint_text" else item["header"]
            if not re.search(r"\b" + re.escape(symbol) + r"\b", declarations(header)):
                raise ValueError(f"Missing {symbol} in {header}")
            headers[symbol] = header
        status = item["platforms"]
        native[slug] = dict(route=route, symbols=headers, status=status["native"],
                            requiredFlags=item["required_flags"])
        if item["browser_capable"]:
            scene = item["scene_id"]
            spec = definitions[scene]
            scenes[slug] = dict(sceneId=scene, route=route, scalar=status["web_scalar"],
                                simd128=status["web_simd128"], props=spec["props"],
                                actions=spec["actions"], nodeActions=spec.get("nodeActions", {}))
            if "batchActions" in spec:
                scenes[slug]["batchActions"] = spec["batchActions"]
    return dict(version=1, siteBase="https://olgunozoktas.github.io/gpui-c/", gallery=gallery,
                native=dict(components=native, agent=native_agent()), wasm=dict(scenes=scenes))
