"""Run isolated CPU samples of the original, native and chunked string stores."""
import itertools
import json
from pathlib import Path
import subprocess
import tempfile


def sample(directory):
    root = Path(directory)
    ref = "161503deb4ca9f3408f8c4065e3768c15bb362ac"
    original = root / "old.c"
    original.write_bytes(subprocess.check_output(["git", "show", ref + ":src/core/intern.c"]))
    builds = {"baseline": [original], "native": ["src/core/intern.c"],
              "chunked": ["-DGPUI_INTERN_CHUNKED=1", "src/core/intern.c"]}
    data = dict(baseline=ref, compiler=subprocess.check_output(["clang", "--version"], text=True).splitlines()[0],
                visits=[])
    for name, args in builds.items():
        subprocess.run(["clang", "-O3", "-std=c23", "-Iinclude", "benchmarks/bench_interner.c",
                        *args, "src/core/memory.c", "src/core/collections.c", "-lm",
                        "-Wl,--wrap=gpui_arena_init", "-Wl,--wrap=gpui_arena_destroy",
                        "-o", root / name], check=True)
        subprocess.check_output([root / name, "10000", "16", "2"])
    for order in itertools.permutations(builds):
        rows = {}
        for name in order:
            rows[name] = json.loads(subprocess.check_output([root / name, "100000", "16", "10"]))
            if rows[name]["destroyed_live_bytes"] or rows[name]["duplicate_allocs"]:
                raise ValueError("allocation regression")
        data["visits"].append(dict(order=order, results=rows))
    return data


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        print(json.dumps(sample(directory), allow_nan=False))
