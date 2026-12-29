"""Compare a fetched UI Kit tree and generated Pages UI with a clean export."""
import argparse
from pathlib import Path
import subprocess
import tempfile

from export_kit import export

ROOT = Path(__file__).resolve().parents[1]


def git(*args, data=None):
    return subprocess.check_output(["git", *args], cwd=ROOT, input=data)


def files(root):
    result = {}
    for path in sorted(root.rglob("*")):
        if path.is_symlink() or not (path.is_file() or path.is_dir()):
            raise ValueError(f"Unexpected entry {path}")
        if path.is_file():
            result[path.relative_to(root).as_posix()] = path
    return result


def match(expected, actual, label):
    changed = sorted(k for k in expected.keys() | actual.keys() if expected.get(k) != actual.get(k))
    if changed:
        raise SystemExit(f"{label} differs from export in {len(changed)} files including {changed[:8]}")
    print(f"{label} matches all {len(expected)} files")


def check(revision, pages):
    tree = git("rev-parse","--verify","--end-of-options",revision+"^{tree}").decode().strip()
    entries = {}
    for item in git("ls-tree","-rz",tree).split(b"\0"):
        if item:
            metadata, name = item.split(b"\t",1)
            entries[name.decode()] = metadata.decode()
    with tempfile.TemporaryDirectory() as tmp:
        source = Path(tmp)/"source"
        export(source)
        paths = files(source)
        hashes = git("hash-object","--no-filters",*map(str,paths.values())).decode().splitlines()
        expected = {name:"100644 blob "+digest for name,digest in zip(paths,hashes,strict=True)}
        match(expected,entries,revision)
        match({k[5:]:v.read_bytes() for k,v in paths.items() if k.startswith("docs/")},
              {k:v.read_bytes() for k,v in files(pages).items()}, "Pages UI")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--revision",default="origin/ui-kit")
    parser.add_argument("--pages",type=Path,default=ROOT/"_site/ui")
    args = parser.parse_args()
    check(args.revision,args.pages)
