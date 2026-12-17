#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Estimate incremental fragment work using the user's local ER12 profile."""
import argparse
import csv
import json
from pathlib import Path
import re
from statistics import mean
import sys
import tempfile
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT), str(ROOT / 'validation')]
from replay import inputs, require, FIELDS, stats
from performance import fingerprint

LINE = re.compile(r'^\s*([\d.]+) ms/frame\s+[\d.]+/frame\s+pass (.+?) vs ([0-9a-f]{16}) ps ([0-9a-f]{16})\s*$', re.M)
PASSES = {
    '1280x720 [A2B10G10R10UnormPack32 R8G8B8A8Unorm R8G8B8A8Srgb - - ] depth D32SfloatS8Uint': 'gbuffer',
    '4096x4096 [] depth D16Unorm': 'd16'
}


def compare(directory, groups):
    report = {}
    matched = {}
    for mode in ['pairs', 'single']:
        with (directory / (mode + '.csv')).open() as f:
            rows = {(r['case'], r['stage']): {k:int(v) for k,v in r.items()
                    if k not in ('case','stage')} for r in csv.DictReader(f)}
        for (m, label), pairs in groups.items():
            if m != mode:
                continue
            diffs = []
            for n, files in enumerate(pairs, 1):
                key = f'{label}-{n:03d}'
                if m == 'pairs':
                    vs = rows.pop((key, 'VS'))
                    require(all(vs['new_'+k] == vs['prev_'+k] for k in FIELDS), 'VS '+key)
                r = rows.pop((key,'FS'))
                require(all(r['new_'+k] == r['prev_'+k] for k in ('kill','outputs','buffers')), 'side effect '+key)
                diffs.append(dict(r, case=key, **{'old_'+k:r['prev_'+k] for k in FIELDS}))
                if m == 'pairs':
                    # Logs do not identify the permutation. Use the smallest saving.
                    ids = tuple(p.stem[2:18] for p in files)
                    old, new = [sum(r[s+k] for k in ('IR3','ss_wait','sy_wait'))
                                for s in ('prev_','new_')]
                    penalty = max(0, r['new_pre'] - r['prev_pre'])
                    ratio = (old - new - penalty) / max(old, 1)
                    tag = (label, *ids)
                    matched[tag] = min(matched.get(tag, 1.), ratio)
            a = stats(diffs)
            for k in ('longer','more_wait','more_slots_plus_wait','more_regs','fewer_waves','more_spill'):
                require(a[k] == 0, label+' '+k)
            a['preamble_up'] = sum(r['new_pre'] > r['old_pre'] for r in diffs)
            a['changed'] = sum(any(r['new_'+k] != r['old_'+k] for k in FIELDS) for r in diffs)
            report[mode+'_'+label] = a
        require(not rows, 'Unexpected rows')
    return report, matched


def profile(log, matched):
    # Fixed warmup. Missing labels get zero credit. Never add GPU hot PS
    # aggregates on top of the individual labels, or include queue gaps.
    blocks = re.split(r'^GPU profile: (?=\d)', log, flags=re.M)[6:]
    require(blocks, 'missing profile windows')
    totals = []
    for block in blocks:
        p = dict(gbuffer=0., d16=0., matched_ms=0., changed_ms=0.)
        for ms, desc, vs, fs in LINE.findall(block):
            label = PASSES.get(desc)
            ratio = matched.get((label, vs, fs))
            if ratio is None:
                continue
            p['matched_ms'] += float(ms)
            if ratio:
                p['changed_ms'] += float(ms)
            p[label] += float(ms)*ratio
        totals.append(p)
    out = {k:mean(t[k] for t in totals) for k in totals[0]}
    out['windows'] = len(blocks)
    out['full_exposure_ms'] = out['gbuffer'] + out['d16']
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ['cache','replay','log']:
        ap.add_argument(name, type=Path)
    args = ap.parse_args()
    with tempfile.TemporaryDirectory() as tmp, ZipFile(args.cache) as z:
        report, matched = compare(args.replay, inputs(z, Path(tmp)))
    log = args.log.read_text(errors='replace')
    require('ER12 source=' in log, 'expected ER12 control log')
    weights = profile(log, matched)
    groups = [v for k,v in report.items() if k.startswith('pairs_')]
    result = dict(source=fingerprint(), reference='ER12', compiler=report,
                  replay_passed=True, wait_reduction=all(x['waits'][1]<x['waits'][0] for x in groups),
                  cpu_gain_preserved=None, projection=weights,
                  fragment_projection_ms=0.5*weights['full_exposure_ms'])
    print(json.dumps(result, indent=2, allow_nan=False))


if __name__ == '__main__':
    main()
