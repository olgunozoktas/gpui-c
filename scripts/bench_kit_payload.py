"""Compare registry group source sizes and offline ZIPs in two built ui directories."""
import argparse
import gzip
import hashlib
import io
import json
from pathlib import Path, PurePosixPath
import re
from zipfile import ZipFile
import zlib

from kit_modules import IMPORT


BASE = "a8bb94a"
PIN = "f51b662620b9f1f14dafbe56da08b6c8541de907e71f51f3512245a57f838176"
METRICS = ("raw_bytes", "gzip_bytes", "zip_bytes")


def sha(data):
    return hashlib.sha256(data).hexdigest()


def manifest(data):
    entries = {}
    for line in data.decode().splitlines():
        digest, name = line.split("  ", 1)
        if name in entries or not re.fullmatch("[a-f0-9]{64}", digest):
            raise ValueError("Invalid manifest entry: " + name)
        entries[name] = digest
    return entries


def check_archive(data, slug, files, module, sources):
    expected = {"src/" + name: sources[name] for name in files}
    expected["LICENSE"] = sources["LICENSE"]
    with ZipFile(io.BytesIO(data)) as archive:
        names = archive.namelist()
        if len(names) != len(set(names)) or set(names) != set(expected) | {"example.js", "index.html"}:
            raise ValueError("Wrong archive members for " + slug)
        for name, source in expected.items():
            if archive.read(name) != source:
                raise ValueError(f"{slug}: stale {name}")
        html = archive.read("index.html").decode()
        css = ["src/" + name for name in files if name.endswith(".css")]
        if re.findall(r'(?:src|href)="([^"]+)"', html) != [*css, "example.js"]:
            raise ValueError("Unexpected offline entry links for " + slug)
        # The kit build supports only one-line named imports of local files.
        pending = ["example.js"]
        seen = set()
        while pending:
            name = pending.pop()
            if name in seen:
                continue
            seen.add(name)
            code = archive.read(name).decode()
            if re.search(r"""\bimport\b|\bexport\b[^;]*?\bfrom\s*['"]""", IMPORT.sub("", code)):
                raise ValueError(f"{slug}: unsupported dependency syntax in {name}")
            for match in IMPORT.finditer(code):
                path = str(PurePosixPath(name).parent / match[3])
                if not match[3].startswith("./") or path not in expected or not path.endswith(".js"):
                    raise ValueError(f"{slug}: missing import {match[3]} in {name}")
                pending.append(path)
        if "src/" + module not in seen:
            raise ValueError("Missing registered module in " + slug)
        for name in css:
            if re.search(rb"@import|url\s*\(", expected[name], re.I):
                raise ValueError(f"{slug}: unverified CSS resource in {name}")


def measure(root, pin=None):
    sums = (root / "SHA256SUMS").read_bytes()
    files = manifest(sums)

    def read(name):
        if name not in files or PurePosixPath(name).is_absolute() or ".." in PurePosixPath(name).parts:
            raise ValueError("Unexpected build path: " + name)
        data = (root / name).read_bytes()
        if sha(data) != files[name]:
            raise ValueError("Build digest mismatch for " + name)
        return data

    raw = read("src/registry.json")
    if pin and sha(raw) != pin:
        raise ValueError("Expected ui/src/registry.json from " + BASE)
    registry = json.loads(raw)
    entries = registry["agents"]["components"]
    if set(entries) != set(registry["groups"]):
        raise ValueError("Agent and source groups differ")
    source_manifest = manifest(read("src/SHA256SUMS"))
    names = {name for group in registry["groups"].values() for name in group}
    sources = {}
    for name in names | {"LICENSE"}:
        data = read("src/" + name)
        if sha(data) != registry["files"][name] or sha(data) != source_manifest[name]:
            raise ValueError("Source digest mismatch for " + name)
        sources[name] = data
    compressed = {name: len(gzip.compress(sources[name], compresslevel=9, mtime=0)) for name in names}

    def sizes(group):
        return dict(raw_bytes=sum(len(sources[name]) for name in group),
                    gzip_bytes=sum(compressed[name] for name in group))

    groups = {}
    for slug, group in registry["groups"].items():
        if len(group) != len(set(group)):
            raise ValueError("Duplicate source in " + slug)
        archive = read(slug + ".zip")
        check_archive(archive, slug, group, entries[slug]["module"], sources)
        groups[slug] = dict(files=group, **sizes(group), zip_bytes=len(archive), zip_sha256=sha(archive))
    return dict(registry_sha256=sha(raw), manifest_sha256=sha(sums), groups=groups,
                sums={key: sum(row[key] for row in groups.values()) for key in METRICS},
                unique_sources=sizes(names))


def difference(before, after):
    def subtract(a, b):
        return {key: b[key] - a[key] for key in METRICS if key in a}

    if before["groups"].keys() != after["groups"].keys():
        raise ValueError("Group sets differ across builds")
    return dict(groups={slug: subtract(row, after["groups"][slug]) for slug, row in before["groups"].items()},
                sums=subtract(before["sums"], after["sums"]),
                unique_sources=subtract(before["unique_sources"], after["unique_sources"]))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    args = parser.parse_args()
    before = measure(args.before, PIN)
    after = measure(args.after)
    print(json.dumps(dict(
        baseline=BASE, before=before, after=after, delta=difference(before, after),
        gzip_level=9, zlib=zlib.ZLIB_RUNTIME_VERSION,
        scope="Static registry group sources. Gzip each file separately. Sums count shared files once "
              "per group, unique_sources once per path. ZIP bytes include example, HTML and license. "
              "Delta is after minus before. No transport, execution or caching measurements."
    ), separators=(",", ":")))
