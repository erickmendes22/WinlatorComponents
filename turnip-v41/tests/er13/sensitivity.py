#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Compare ER8, ER12 and the current candidate under identical profile weights."""
import argparse
import csv
import json
from pathlib import Path
import tempfile
from zipfile import ZipFile
from report import inputs, profile, require


def ratios(groups, directory, side, new):
    with (directory/'pairs.csv').open() as f:
        rows = {r['case']:r for r in csv.DictReader(f) if r['stage']=='FS'}
    weights = {}
    for (mode, label), pairs in groups.items():
        if mode != 'pairs':
            continue
        for i, p in enumerate(pairs, 1):
            key = (label, *(f.stem[2:18] for f in p))
            r = rows.pop(f'{label}-{i:03d}')
            x, y = [sum(int(r[k+'_'+t]) for t in ('IR3', 'ss_wait', 'sy_wait'))
                    for k in (side, new)]
            diff = max(0, int(r[new+'_pre'])-int(r[side+'_pre']))
            weights[key] = min(weights.get(key, 1.), (x-y-diff)/max(x, 1))
    require(not rows, 'cache does not match replay')
    return weights


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('cache', type=Path)
    ap.add_argument('replay', type=Path)
    ap.add_argument('logs', type=Path, nargs='+')
    args = ap.parse_args()
    with tempfile.TemporaryDirectory() as tmp, ZipFile(args.cache) as z:
        groups = inputs(z, Path(tmp))
        tables = {name:ratios(groups, args.replay, a, b) for name,a,b in (
            ('ER8_to_ER12','old','prev'), ('ER8_to_candidate','old','new'),
            ('ER12_to_candidate','prev','new'))}
    results = []
    for f in args.logs:
        log = f.read_text(errors='replace')
        result = {}
        for name, r in tables.items():
            q = profile(log, r)
            q['half_exposure_ms'] = q['full_exposure_ms']/2
            result[name] = q
        results.append(result)
    print(json.dumps(results, indent=2, allow_nan=False))


if __name__ == '__main__':
    main()
