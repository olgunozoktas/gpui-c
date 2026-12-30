"""Compare unloaded native glyph rasterizers on matching Linux builds."""
import argparse
import json
from pathlib import Path
import statistics
import subprocess


def run():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('legacy', type=Path)
    parser.add_argument('scalar', type=Path)
    parser.add_argument('optimized', type=Path)
    parser.add_argument('report', type=Path)
    args = parser.parse_args()
    paths = dict(legacy=args.legacy, scalar=args.scalar, optimized=args.optimized)
    runs = {k: [] for k in paths}
    hashes = {}
    order = list(paths)
    for _ in range(6):
        for key in order:
            result = json.loads(subprocess.check_output([paths[key].resolve()]))
            if [r['px'] for r in result] != [14, 26]:
                raise ValueError('Unexpected glyph sizes')
            for row in result:
                if len(row['shape_ns']) != 101:
                    raise ValueError('Expected 101 timings')
                group = (key == 'legacy', row['px'])
                if hashes.setdefault(group, row['atlas_fnv64']) != row['atlas_fnv64']:
                    raise ValueError('Inconsistent atlas pixels')
            runs[key].append(result)
        order = order[1:] + order[:1]
    for key, results in runs.items():
        for i in (0, 1):
            times = sorted(ns for r in results for ns in r[i]['shape_ns'])
            print(key, results[0][i]['px'], statistics.median(times), times[575])
    report = dict(scope='Fresh 512x512 atlas, 107 characters, no system face. Shape only.',
                  warmups=10, order='legacy scalar optimized, rotate left each round', runs=runs)
    args.report.write_text(json.dumps(report, separators=(',', ':')) + '\n')


if __name__ == '__main__':
    run()
