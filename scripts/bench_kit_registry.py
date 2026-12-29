"""Measure static discovery overhead using the same source hashes for all formats."""
import gzip
import hashlib
import json
from pathlib import Path
import tempfile
from zipfile import ZipFile

from export_kit import export


def measure():
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp) / "kit"
        export(root)
        raw = (root / "registry.json").read_bytes()
        registry = json.loads(raw)
        targets = registry.pop("platforms")
        portable = (json.dumps(registry, indent=2) + "\n").encode()
        agents = registry.pop("agents")
        legacy = (json.dumps(registry, indent=2) + "\n").encode()
        components = agents["components"]
        examples = [root / "docs" / (slug + ".zip") for slug in components]
        for path in examples:
            with ZipFile(path) as package:
                assert all(Path(name).name != "registry.json" for name in package.namelist())
        return {
            "sha256": hashlib.sha256(raw).hexdigest(),
            "gallery": len(targets["gallery"]),
            "native": len(targets["native"]["components"]),
            "wasm": len(targets["wasm"]["scenes"]),
            "groups": len(components),
            "views": sum(len(entry["views"]) for entry in components.values()),
            "format": {key: {"bytes": len(body), "gzip9": len(gzip.compress(body, compresslevel=9, mtime=0))}
                       for key, body in (("filesAndGroups", legacy), ("withAgents", portable), ("withPlatforms", raw))},
            "scope": "Same file digests and groups. Pretty-printed UTF-8 JSON with trailing newline. "
                     "Local gzip level 9. Individual examples exclude the registry. No network or runtime timing.",
        }


if __name__ == "__main__":
    print(json.dumps(measure(), indent=2))
