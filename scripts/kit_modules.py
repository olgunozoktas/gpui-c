"""Build browser-only module copies. Keep source trees and offline examples intact."""
import hashlib
import re

from verify_kit import PUBLIC

# Reviewed kit modules use one-line named imports of local siblings. Do not
# interpret arbitrary JS or infer paths from the public registry.
IMPORT = re.compile(r"""^(import \{[^{}\n]+\} from )(["'])([^"'\n]+)\2;$""", re.M)
MODULES = tuple(name for name in PUBLIC if name.endswith(".js"))


def rewrite(source, prefix, target, resolve):
    def replace(match):
        name = match[3].removeprefix(prefix)
        if not match[3].startswith(prefix) or name not in MODULES:
            raise ValueError(f"Unexpected kit import {match[3]}")
        return f"{match[1]}{match[2]}{target}{resolve(name)}{match[2]};"

    return IMPORT.sub(replace, source)


def compile_modules(directory, roots=MODULES):
    """Finalize children first so changing a child also changes each importer URL."""
    output, urls, pending = {}, {}, set()

    def resolve(name):
        if name in pending:
            raise ValueError(f"Cyclic kit import at {name}")
        if name not in urls:
            pending.add(name)
            source = (directory / name).read_text(encoding="utf-8")
            other = IMPORT.sub("", source)
            if re.search(r"\bimport\b|\bexport\b[^;]*?\bfrom\s*['\"]", other):
                raise ValueError(f"Unsupported kit module syntax in {name}")
            data = rewrite(source, "./", "./", resolve).encode()
            output[name] = data
            urls[name] = name + "?v=" + hashlib.sha256(data).hexdigest()[:24]
            pending.remove(name)
        return urls[name]

    for name in sorted(roots):
        if name not in MODULES:
            raise ValueError(f'Unknown kit module: {name}')
        resolve(name)
    return output, urls


def entry_imports(path, source):
    # The only other imports in these controllers are the WASM loader and
    # import.meta.url for the worker. Reject new untracked dependencies.
    other = IMPORT.sub("", source).replace("import.meta.url", "")
    other = re.sub(r'await import\("\.\./wasm/gpui-c\.js\?v=[a-f0-9]{24}"\)', "", other)
    if re.search(r"\b(?:import|export)\b", other):
        raise ValueError(f"Unsupported entry syntax in {path}")
    return [m[3] for m in IMPORT.finditer(source)]


def publish(directory, out, entries):
    """Link only modules used by the hosted previews and their controllers."""
    sources = [(path, path.read_text(encoding="utf-8"), prefix, target)
               for path, prefix, target in entries]
    roots = {url.removeprefix(prefix) for path, source, prefix, _ in sources
             for url in entry_imports(path, source)}
    modules, urls = compile_modules(directory, roots)
    out.mkdir()
    for name, data in modules.items():
        (out / name).write_bytes(data)
    for path, source, prefix, target in sources:
        linked = rewrite(source, prefix, target, urls.__getitem__)
        if linked == source:
            raise ValueError(f"No kit imports found in {path}")
        path.write_bytes(linked.encode())


def verify_runtime(directory, out, entries):
    """Check each browser entry against a clean build from reviewed inputs."""
    roots = set()
    links = []
    for path, prefix in entries:
        imports = entry_imports(path, path.read_text(encoding="utf-8"))
        links.append((path, prefix, imports))
        if not imports or any(not url.startswith(prefix) for url in imports):
            raise ValueError(f"Missing or unexpected module link in {path}")
        for url in imports:
            roots.add(url.removeprefix(prefix).partition("?")[0])
    modules, urls = compile_modules(directory, roots)
    if set(modules) != {p.name for p in out.iterdir()}:
        raise ValueError(f"Unexpected module inventory in {out}")
    for name, expected in modules.items():
        if (out / name).read_bytes() != expected:
            raise ValueError(f"Module content mismatch: {name}")
    for path, prefix, imports in links:
        valid = {prefix + url for url in urls.values()}
        if not set(imports) <= valid:
            raise ValueError(f"Stale module link in {path}")
