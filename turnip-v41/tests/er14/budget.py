#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Rank matched fragment workloads. Zero waits is a counterfactual, never credit."""
import argparse
import csv
import json
import re
from collections import Counter
import sys
import tempfile
from pathlib import Path
from zipfile import ZipFile
sys.path.insert(0, str(Path(__file__).resolve().parent.parent/'er13'))
from report import inputs, require, profile, LINE, PASSES
from sensitivity import ratios


def budget(groups, replay, log):
    weights = ratios(groups, replay, 'old', 'new')
    with (replay/'pairs.csv').open() as f:
        rows = {r['case']:r for r in csv.DictReader(f) if r['stage']=='FS'}
    waits, workload = {}, {}
    for (mode, label), pairs in groups.items():
        if mode != 'pairs':
            continue
        for i, pair in enumerate(pairs, 1):
            key = (label, *(p.stem[2:18] for p in pair))
            r = rows.pop(f'{label}-{i:03d}')
            old = sum(int(r['old_'+k]) for k in ('IR3','ss_wait','sy_wait'))
            require(old > 0, 'empty reference')
            cost = int(r['new_IR3'])+max(0,int(r['new_pre'])-int(r['old_pre']))
            waits[key] = min(waits.get(key,1.), 1.-cost/old)
            workload[key] = 1.
    require(not rows and weights.keys()==waits.keys(), 'mismatched data')
    blocks = re.split(r'^GPU profile: (?=\d)', log, flags=re.M)[6:]
    require(blocks, 'missing profile windows')
    times = Counter()
    for block in blocks:
        for elapsed, desc, vs, fs in LINE.findall(block):
            times[PASSES.get(desc), vs, fs] += .5*float(elapsed)/len(blocks)
    def ms(w):
        return sum(times[k]*ratio for k,ratio in w.items())
    actual, hypothetical, full = map(ms, (weights,waits,workload))
    require(actual <= hypothetical+1e-9 and hypothetical <= full+1e-9, 'invalid budget')
    require(abs(actual-.5*profile(log,weights)['full_exposure_ms'])<1e-9,
            'inconsistent profile')
    by_fs = {}
    for key in weights:
        by_fs.setdefault((key[0],key[2]), []).append(key)
    entries = []
    # Count only logged pairs. Unknown permutations use the smallest saving.
    for (label,fs),keys in by_fs.items():
        remaining = {k:workload[k]-weights[k] for k in keys}
        # One window-weighted record per fragment shader.
        left = ms(remaining)
        if left > 0:
            entries.append(dict(group=label,fs=fs,remaining_model_ms=left,
                                future_if_no_wait_ms=ms({k:waits[k]-weights[k] for k in keys})))
    require(abs(sum(e['remaining_model_ms'] for e in entries)+actual-full)<1e-8,
            'workload counted twice')
    return dict(ER8_to_ER14_ms=actual, hypothetical_zero_ss_sy_ms=hypothetical,
                extra_needed_after_zero_wait_ms=max(0,1.-hypothetical),
                ranking=sorted(entries,key=lambda e:-e['remaining_model_ms']))


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('cache',type=Path)
    p.add_argument('replay',type=Path)
    p.add_argument('logs',nargs='+',type=Path)
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as tmp, ZipFile(args.cache) as z:
        groups=inputs(z,Path(tmp))
        print(json.dumps([budget(groups,args.replay,f.read_text(errors='replace'))
                          for f in args.logs],indent=2,allow_nan=False))
