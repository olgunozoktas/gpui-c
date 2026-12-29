"""Cross-check exported target inventories independently of the generator."""
import json
import re
from pathlib import Path

from platform_registry import gallery_entries

ROOT = Path(__file__).resolve().parents[1]


def check_platforms(registry):
    targets = registry["platforms"]
    assert targets["version"] == 1
    assert targets["siteBase"] == "https://olgunozoktas.github.io/gpui-c/"
    groups = registry["agents"]["components"]
    examples = json.loads((ROOT / "docs/component-map.json").read_text())["browser_examples"]
    gallery = targets["gallery"]
    assert set(gallery) == set(examples)
    for slug, entry in gallery.items():
        owners = [group for group, spec in groups.items() if slug in spec["views"]]
        assert owners == ([] if entry["group"] is None else [entry["group"]])
        assert entry["module"] in registry["files"]
        assert entry["module"] == examples[slug] + (".css" if slug == "responsive-layout" else ".js")
    for invalid in ({"login":"fields"}, {"../login":"account"}, {"unknown":"missing"}):
        try:
            gallery_entries(groups, registry["files"], {**examples, **invalid})
        except ValueError:
            continue
        raise AssertionError(invalid)

    native = targets["native"]
    scenes = targets["wasm"]["scenes"]
    catalog = json.loads((ROOT / "docs/catalog.json").read_text())["components"]
    assert set(native["components"]) == {item["id"] for item in catalog}
    assert set(scenes) == {item["id"] for item in catalog if item["browser_capable"]}
    for item in catalog:
        slug = item["id"]
        entry = native["components"][slug]
        assert entry["route"] == item["route"]
        assert entry["status"] == item["platforms"]["native"]
        assert entry["requiredFlags"] == item["required_flags"]
        assert set(entry["symbols"]) == set(item["symbols"])
        for symbol, header in entry["symbols"].items():
            assert re.search(r"\b" + symbol + r"\b", (ROOT / header).read_text())
        if slug in scenes:
            scene = scenes[slug]
            assert scene["sceneId"] == item["scene_id"] and scene["route"] == item["route"]
            assert scene["scalar"] == item["platforms"]["web_scalar"]
            assert scene["simd128"] == item["platforms"]["web_simd128"]
            assert scene["props"] == item["props"]
            assert scene["actions"] == item.get("actions", [])
            assert scene.get("batchActions", []) == item.get("batchActions", [])
            assert scene["nodeActions"] == item.get("nodeActions", {})
    agent = native["agent"]
    assert agent["idType"] == "uint64_t"
    actions = "click focus set_checked set_expanded set_value select_tab".split()
    other = "reserve patch truncate remove_range append emit snapshot find properties actions pixel set_modal".split()
    assert agent["actions"] == {"GPUI_AGENT_" + s.upper():1 << i for i,s in enumerate(actions)}
    assert sorted(agent["functions"]) == sorted("gpui_window_agent_" + s for s in actions + other)
