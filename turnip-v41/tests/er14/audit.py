#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Private shader census and incremental ER13 vs ER14 checks."""
import argparse
import csv
import json
from collections import Counter, defaultdict
from pathlib import Path, PurePosixPath
import re
import struct
import sys
import tempfile
from zipfile import ZipFile

HERE = Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'er13'))
from report import compare, inputs, profile, require
from audit_io import inspect
from replay import FIELDS, SUFFIX
from performance import fingerprint


def census(archive, log):
    stages = {}
    populations = defaultdict(set)
    counts = defaultdict(Counter)
    keys = 0
    files = [e for e in archive.infolist() if PurePosixPath(e.filename).parent.name.endswith(SUFFIX)]
    for entry in files:
        m = re.fullmatch(r'0x([0-9a-f]{16})_(\d{1,9})\.spv',PurePosixPath(entry.filename).name)
        if not m:
            continue
        a, b = int(m[1],16),int(m[2])
        stage = (a^(b+0x9e3779b9+(a<<12)+(a>>4))) % (1<<64)
        require(stage not in stages, 'ambiguous module')
        stages[stage] = (a,entry)
    omitted = {int(x,16) for x in re.findall(r'Elden depth: elided PS ([0-9a-fA-F]+) ',log)}
    for entry in files:
        if entry.file_size != 1602 or not re.fullmatch(r'g_0x[0-9a-f]{16}\.key',PurePosixPath(entry.filename).name):
            continue
        data = archive.read(entry)
        version,kind,fs,_,_,vs,_ = struct.unpack_from('<II5Q',data)
        require(version==8 and kind==0 and vs, 'unsupported graphics key')
        keys += 1
        n = struct.unpack_from('<I',data,188)[0]
        counts[n]['keys'] += 1
        if fs:
            populations[n].add(fs)
        else:
            counts[n]['keys_without_fs'] += 1
    total = 0
    for n, keys_in_group in populations.items():
        for stage in keys_in_group:
            shader, entry = stages[stage]
            total += entry.file_size
            require(20<=entry.file_size<=16*1024**2 and total<=512*1024**2, 'unexpected shader size')
            binary = archive.read(entry)
            require(binary[:4]==b'\x03\x02\x23\x07' and len(binary)%4==0, 'bad SPIR-V')
            flags = inspect(binary)
            counts[n]['modules'] += 1
            for key in ('color_locations','discard_ops','frag_depth'):
                counts[n][key] += int(bool(flags[key]))
            # Absence of these operations alone cannot prove shader removal
            # safe. A full check would also need stores, atomics, masks,
            # stencil, pipeline statistics and application state.
            if not any(flags[k] for k in ('color_locations','discard_ops','frag_depth')):
                counts[n]['inspect_further'] += 1
                counts[n]['already_omitted_in_log'] += int(shader in omitted)
    return dict(graphics_keys=keys,by_attachment_count=dict(sorted(counts.items())))


def incremental(previous, current, out):
    out.mkdir(exist_ok=True)
    for group in ('single','pairs'):
        with (previous/(group+'.csv')).open() as f:
            table = {(r['case'],r['stage']):r for r in csv.DictReader(f)}
        with (current/(group+'.csv')).open() as f, (out/(group+'.csv')).open('w') as target:
            reader = csv.DictReader(f)
            writer = csv.DictWriter(target, fieldnames=reader.fieldnames, lineterminator='\n')
            writer.writeheader()
            for row in reader:
                ref = table.pop((row['case'],row['stage']))
                require(all(row[s+k]==ref[s+k] for k in FIELDS for s in ('old_','prev_')),
                        'expected identical ER8 and ER12 controls')
                row.update({'prev_'+k:ref['new_'+k] for k in FIELDS})
                writer.writerow(row)
            require(not table, 'missing cases')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for k in ('cache','er13','er14','log'):
        p.add_argument(k,type=Path)
    args = p.parse_args()
    log = args.log.read_text(errors='replace')
    require('ER12 source=' in log, 'expected ER12 log')
    with tempfile.TemporaryDirectory() as d, ZipFile(args.cache) as z:
        groups = inputs(z,Path(d))
        inventory = census(z,log)
        output = Path(d)/'incremental'
        incremental(args.er13,args.er14,output)
        metrics, ratios = compare(output,groups)
        weights = profile(log,ratios)
    print(json.dumps(dict(source=fingerprint(),reference='ER13',census=inventory,
                     compiler=metrics,projection=weights,
                     half_exposure_ms=weights['full_exposure_ms']/2),indent=2,allow_nan=False))


if __name__=='__main__':
    main()
