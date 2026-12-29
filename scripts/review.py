"""Prepare local review inputs with Alibaba Open Code Review, delegation mode."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "build" / "review"


def command(cwd, *args):
    return subprocess.check_output(args, cwd=cwd)


def prepare(repo, mode, flags):
    out = OUT / mode
    out.mkdir(parents=True, exist_ok=True)
    ocr = os.environ.get("OCR_BIN", "ocr")
    preview = json.loads(command(repo, ocr, "delegate", "preview", "--format", "json", *flags))
    paths = [row["path"] for row in preview["reviewable_files"]]
    batches = []
    for i in range(0, len(paths), 50):
        batches.append(json.loads(command(repo, ocr, "delegate", "rule", "--format", "json",
                                          *flags, "--", *paths[i:i + 50])))
    for name, data in (("preview", preview), ("rules", batches)):
        (out / f"{name}.json").write_text(json.dumps(data, indent=2) + "\n")
    print(f"{mode}: {len(paths)} reviewable, {preview['excluded_count']} excluded. See {out}")


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    scope = cli.add_mutually_exclusive_group()
    scope.add_argument("--base", help="Compare the merge base with HEAD, excluding local edits")
    scope.add_argument("--all", action="store_true", help="Snapshot all current tracked and nonignored files")
    args = cli.parse_args()
    if not args.all:
        prepare(ROOT, "range" if args.base else "workspace", ["--from", args.base] if args.base else [])
        return
    # A disposable empty baseline lets OCR apply its normal selection to a whole tree.
    # Do not copy repository metadata, symlinks, or ignored build products.
    files = command(ROOT, "git", "--no-pager", "ls-files", "-z", "--cached", "--others",
                    "--exclude-standard").split(b"\0")
    with tempfile.TemporaryDirectory() as folder:
        repo = Path(folder)
        command(repo, "git", "--no-pager", "init", "-q")
        command(repo, "git", "--no-pager", "-c", "user.email=local@example.invalid",
                "-c", "user.name=Review", "commit", "-q", "--allow-empty", "-m", "Empty baseline")
        for entry in files:
            if not entry:
                continue
            rel = Path(os.fsdecode(entry))
            src = ROOT / rel
            if src.is_symlink() or not src.is_file() or not src.resolve().is_relative_to(ROOT):
                continue
            (repo / rel).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(src, repo / rel)
        command(repo, "git", "--no-pager", "add", "-f", "--all")
        prepare(repo, "all", [])


if __name__ == "__main__":
    main()
