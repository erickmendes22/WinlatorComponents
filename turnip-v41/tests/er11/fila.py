#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Reproduce the CPU handoff test and aggregate alternating A/B rounds."""
from pathlib import Path
from statistics import median
from tempfile import TemporaryDirectory
import argparse
import csv
import subprocess

ROOT = Path(__file__).resolve().parent
SOURCE = ROOT.parents[1]
FILES = ['fila.csv'] + [f'fila{x}.csv' for x in range(2, 6)]
COUNTS = (1, 8, 32, 128, 256)
METRICS = ('worker_cpu_ns', 'roundtrip_ns', 'locks_per_batch')


def aggregate(path):
    out = []
    for name in FILES:
        with (path / name).open() as source:
            values = list(csv.DictReader(source))
        keys = {(int(x['entries']), int(x['round']), x['mode']) for x in values}
        expected = {(n, k, m) for n in COUNTS for k in range(15) for m in ('ER8','ER11')}
        if keys != expected or len(values) != len(expected):
            raise ValueError(f'not a complete paired run: {name}')
        for n in COUNTS:
            row = dict(n=n, test=name)
            for key in METRICS:
                for mode in ('ER8', 'ER11'):
                    data = [float(x[key]) for x in values
                            if int(x['entries']) == n and x['mode'] == mode]
                    if not all(0 < value < float('inf') for value in data):
                        raise ValueError('invalid time or lock count')
                    if key == 'locks_per_batch':
                        owners = 1 + (n - 1 + 7) // 8
                        expected_locks = 2*n if mode == 'ER8' else owners + (n + 15)//16
                        if any(x != expected_locks for x in data):
                            raise ValueError(f'unexpected allocator lock count for {mode}/{n}')
                    row[key+'_'+mode] = median(data)
            out.append(row)
    return out


def benchmark(path):
    path.mkdir(parents=True, exist_ok=False)
    with TemporaryDirectory() as temp:
        # Read the exact header introduced by the ER11 patch.
        diff = (SOURCE / 'er11.patch').read_text()
        section = diff.split('+++ b/src/freedreno/vulkan/er11_pool.h\n', 1)[1]
        header = ''.join(x[1:] for x in section.split('diff --git ', 1)[0].splitlines(True)
                         if x.startswith('+'))
        (Path(temp) / 'er11_pool.h').write_text(header)
        exe = Path(temp) / 'queue'
        subprocess.run(['c++', '-std=c++17', '-O3', '-pthread', '-Wall', '-Wextra',
                        '-Werror', '-I'+temp, '-I'+str(SOURCE), ROOT / 'fila.cpp',
                        '-o', exe], check=True)
        for name in FILES:
            with (path / name).open('w') as out:
                subprocess.run([exe], stdout=out, check=True)
    rows = aggregate(path)
    with (path / 'fila-blocos.csv').open('w') as out:
        writer = csv.DictWriter(out, fieldnames=rows[0], lineterminator='\n')
        writer.writeheader()
        writer.writerows(rows)


def report(path):
    rows = aggregate(path)
    with (path / 'fila-blocos.csv').open() as source:
        recorded = list(csv.DictReader(source))
    if recorded != [{k: str(v) for k, v in row.items()} for row in rows]:
        raise ValueError('round medians differ from the saved summary')
    print('N  CPU_ns(ER8 ER11)  roundtrip_ns(ER8 ER11)  locks(ER8 ER11)')
    for n in COUNTS:
        print(n, *[round(median(x[k] for x in rows if x['n'] == n), 2)
                   for k in list(rows[0])[2:]])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--run', type=Path, help='write a new run to a new directory')
    args = parser.parse_args()
    if args.run:
        benchmark(args.run)
    report(args.run or ROOT / 'dados')
