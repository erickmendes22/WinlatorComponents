#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Linux compiler CPU on linked pairs with changes. Use a trusted local cache."""
from pathlib import Path
import argparse
import csv
import resource
import subprocess
import tempfile
from zipfile import ZipFile
from report import inputs, require, FIELDS


def measure(exe, tasks):
    def used():
        q = resource.getrusage(resource.RUSAGE_CHILDREN)
        return q.ru_utime + q.ru_stime
    before = used()
    for label, entries in tasks.items():
        if not entries:
            continue
        cmd = [str(exe.resolve())]+(['--depth'] if label == 'd16' else [])+['--pairs']
        data = subprocess.check_output(cmd+[str(p) for pair in entries for p in pair], timeout=180)
        require(len(data.splitlines())==len(entries)*4, 'incomplete output')
    return 1000*(used()-before)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('cache','replay','previous','candidate'):
        ap.add_argument(name,type=Path)
    ap.add_argument('--rounds',type=int,default=8)
    args = ap.parse_args()
    with (args.replay/'pairs.csv').open() as f:
        changed = {r['case'] for r in csv.DictReader(f) if r['stage']=='FS' and
                   any(r['new_'+k]!=r['prev_'+k] for k in FIELDS)}
    with tempfile.TemporaryDirectory() as tmp, ZipFile(args.cache) as z:
        groups = inputs(z,Path(tmp))
        tasks = {label:[pair for i,pair in enumerate(entries,1) if f'{label}-{i:03d}' in changed]
                 for (mode,label),entries in groups.items() if mode=='pairs'}
        require(sum(map(len,tasks.values()))==len(changed)>0, 'invalid sample')
        print('round,pairs,previous_ms,candidate_ms')
        for i in range(args.rounds+1):
            order = [args.previous,args.candidate]
            if i%2:
                order.reverse()
            results = {exe:measure(exe,tasks) for exe in order}
            if i:
                print(i,len(changed),results[args.previous],results[args.candidate],sep=',',flush=True)


if __name__ == '__main__':
    main()
