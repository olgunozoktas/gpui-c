"""Export a fresh, offline source tree from the reviewed kit."""
import argparse
import json
import shutil
from pathlib import Path

from build_kit_docs import build as build_docs
from verify_kit import KIT, PUBLIC, verify

BASE = ["kit.css", "agent.js"]
GROUPS = {
    "inbox": BASE + ["inbox.css", "inbox.js"],
    "tasks": BASE + ["tasks.css", "tasks.js"],
    "projects": BASE + ["projects.css", "projects.js"],
    "invitations": BASE + ["shell.css", "shell.js", "invitations.css", "invitations.js"],
    "settings": BASE + ["shell.css", "shell.js", "settings.css", "settings.js"],
    "app-shell": BASE + ["app-shell.css", "app-shell.js"],
    "account": BASE + ["shell.css", "shell.js", "account.css", "account.js"],
    "split-layout": BASE + ["shell.css", "shell.js"],
    "date-range-picker": BASE + ["period.css", "period.js"],
}


def export(destination):
    hashes = verify()
    files = sorted((*PUBLIC, "README.md", "package.json"))
    destination.mkdir(parents=True, exist_ok=False)
    for name in files:
        shutil.copyfile(KIT / name, destination / name)
    registry = {"files": {name: hashes[name] for name in files}, "groups": GROUPS}
    (destination / "registry.json").write_text(json.dumps(registry, indent=2) + "\n")
    (destination / "SHA256SUMS").write_text("".join(f"{hashes[name]}  {name}\n" for name in files))
    build_docs(destination, GROUPS)
    shutil.copyfile(Path(__file__).resolve().parents[1] / "docs/kit-site/AGENTS.md", destination / "AGENTS.md")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    export(parser.parse_args().destination)
