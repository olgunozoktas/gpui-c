"""Check every regular file in a prepared dependency against the pinned archive."""
import hashlib
from pathlib import Path
import stat
import sys
import tarfile


def digest(stream):
    result = hashlib.sha256()
    for chunk in iter(lambda: stream.read(65536), b''):
        result.update(chunk)
    return result.digest()


def check(archive, directory, prefix, expected):
    root = Path(directory)
    prefix = prefix.rstrip('/') + '/'
    if root.is_symlink() or not root.is_dir():
        raise ValueError("expected a regular source directory")
    files = set()
    with open(archive, 'rb') as source:
        if digest(source).hex() != expected:
            raise ValueError("dependency archive digest mismatch")
        source.seek(0)
        with tarfile.open(fileobj=source, mode='r:gz') as tar:
            for entry in tar:
                if entry.isdir() or not entry.name.startswith(prefix):
                    continue
                name = entry.name[len(prefix):]
                if not entry.isfile() or not name or any(x in ('', '.', '..') for x in name.split('/')):
                    raise ValueError("unexpected archive member")
                if name in files or name == '.gpui_verified_stamp.json':
                    raise ValueError("duplicate or reserved path")
                files.add(name)
                path = root / name
                if (path.resolve() != root.resolve() / name or not path.is_file()
                        or path.stat().st_nlink != 1 or path.stat().st_size != entry.size):
                    raise ValueError(f"unexpected file metadata for {name}")
                with tar.extractfile(entry) as baseline, path.open('rb') as actual:
                    if digest(baseline) != digest(actual):
                        raise ValueError(f"source mismatch for {name}")
    if not files:
        raise ValueError("empty dependency")
    for path in root.rglob('*'):
        mode = path.lstat().st_mode
        if stat.S_ISDIR(mode):
            continue
        name = path.relative_to(root).as_posix()
        if not stat.S_ISREG(mode) or (name not in files and name != '.gpui_verified_stamp.json'):
            raise ValueError(f"unexpected dependency entry {name}")


if __name__ == "__main__":
    try:
        check(*sys.argv[1:])
    except (OSError, ValueError, tarfile.TarError) as error:
        sys.exit(f"Dependency verification failed: {error}")
