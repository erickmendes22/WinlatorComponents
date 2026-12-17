#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Check the two queue controls and an optional local IR3 replay against run 49."""
from argparse import ArgumentParser
from pathlib import Path
from statistics import median
import csv
import json
import math
import sys
import fila

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT.parents[1] / 'validation'))
from replay import FIELDS, require, stats
from check import verify
import estimate


def clock(data):
    rows = []
    for i in range(1, 6):
        with (data / f'paginated{i}.csv').open() as f:
            table = list(csv.DictReader(f))
        require([(int(r['n']), int(r['round'])) for r in table] ==
                [(n, j) for n in fila.COUNTS for j in range(1, 6)], 'missing queue sample')
        for r in table:
            owners = (int(r['n'])+7)//8
            require(int(r['loops']) == 2048 and
                    int(r['checksum']) == owners*(2048+64)*(1+4*(owners-1)), 'release checksum')
            require(r['first'] == ('paged' if int(r['round'])%2 else 'batch'), 'order')
        rows.extend(table)
    print('N  CPU_us(paged batch)  roundtrip_us(paged batch)')
    for n in fila.COUNTS:
        times = []
        for metric in ('cpu', 'rtt'):
            for side in ('old', 'new'):
                values = [float(r[f'{side}_{metric}_us']) for r in rows if int(r['n']) == n]
                require(all(math.isfinite(x) and x > 0 for x in values), 'time')
                times.append(round(median(values), 4))
        print(n, *times)


def check_replay(path):
    verify(path)
    summary = json.loads((path/'summary.json').read_text())
    require(summary['checked_local'] is True, 'repeat with --check-local')
    for group in ('pairs', 'single'):
        with (path/(group+'.csv')).open() as f:
            rows = [{k:v if k in ('case','stage') else int(v) for k,v in row.items()}
                    for row in csv.DictReader(f)]
        require(stats(rows) == summary[group]['all_stages'], 'stale comparison')
        previous = []
        for row in rows:
            require(all(row['old_'+k] == row['new_'+k] == row['prev_'+k]
                        for k in ('kill','outputs','buffers')), 'IO mismatch '+row['case'])
            require(row['prev_pre'] >= row['new_pre'], 'preamble regression '+row['case'])
            previous.append(dict(row, **{'old_'+k:row['prev_'+k] for k in FIELDS}))
        delta = stats(previous)
        print(group, 'vs run 49', delta)
        for metric in ('longer','more_wait','more_slots_plus_wait','more_regs',
                       'more_spill','fewer_waves'):
            require(not delta[metric], 'regression vs run 49 in '+metric)
        require(delta['shorter'] > 0, 'no new improvement')


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('--replay', type=Path, help='local replay with --previous from run 49')
    parser.add_argument('--queue', type=Path, default=ROOT/'dados')
    args = parser.parse_args()
    fila.report(args.queue)
    clock(args.queue)
    if args.replay:
        check_replay(args.replay)
    result = estimate.estimate()
    print('active GPU savings, central model (ms)',
          [round(x['gpu_active_saved_ms'], 6) for x in result['central_windows']])
    print('Android gate', result['eligible'])


if __name__ == '__main__':
    main()
