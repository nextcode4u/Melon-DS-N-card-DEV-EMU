#!/usr/bin/env python3
"""Compare both launch modes for the same verified input profiles."""
import argparse
import csv
from pathlib import Path

FIELDS = ('sample', 'source', 'id', 'MiB', 'pages', 'primary')


def read(path):
    results = {}
    with path.open(newline='') as f:
        for row in csv.DictReader(f):
            key = row['sample']
            if not key or key in results or any(not row[k] for k in FIELDS):
                raise ValueError(f'Invalid or duplicate profile in {path}: {key}')
            results[key] = row
    if not results:
        raise ValueError(f'Empty profile list in {path}')
    return results


def compare(ds, dsi, output):
    if ds.keys() != dsi.keys():
        raise ValueError('Different profile lists')
    rows = []
    for name in sorted(ds):
        a, b = ds[name], dsi[name]
        if any(a[k] != b[k] for k in FIELDS):
            raise ValueError(f'Geometry or identity changed for {name}')
        rows.append([a[k] for k in FIELDS] + [a['result'], b['result']])
    with output.open('x', newline='') as f:
        writer = csv.writer(f)
        writer.writerow([*FIELDS, 'DS cold 32 KiB', 'DSi direct 64 KiB'])
        writer.writerows(rows)
    count = sum(r[-2:] == ['pass', 'pass'] for r in rows)
    print(f'{count}/{len(rows)} profiles passed both launch modes')
    return int(count != len(rows))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for field in ('ds', 'dsi', 'output'):
        parser.add_argument(field, type=Path)
    args = parser.parse_args()
    raise SystemExit(compare(read(args.ds), read(args.dsi), args.output))
