#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Re-run the local A840 experiment. Only use trusted cache and compiler files."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import csv
import json
from pathlib import Path, PurePosixPath
import re
import struct
import subprocess
import tempfile
from zipfile import ZipFile

SUFFIX = '-spv19-meta2691694596-key8-srt2-vk-18-44050a31-6863063-native-center1'
GBUFFER = bytes.fromhex('0980000405060700 0a80000405060700 4a82000405060700') + bytes(40)
FIELDS = 'lanes IR3 regs waves spill nop pre ss sy ss_wait sy_wait kill outputs buffers'.split()


def require(ok, msg):
    if not ok:
        raise ValueError(msg)


def inputs(z, tmp):
    # GraphicsPipelineKey v8, little-endian ARM64. No bulk extraction.
    files, keys, roots = {}, [], set()
    for item in z.infolist():
        p = PurePosixPath(item.filename)
        if not p.parent.name.endswith(SUFFIX):
            continue
        roots.add(p.parent)
        match = re.fullmatch(r'0x([0-9a-f]{16})_(\d{1,9})\.spv', p.name)
        if match:
            seed, perm = int(match[1], 16), int(match[2])
            # Renderer HashCombine(u64,u64) maps a module to a stage key.
            key = (seed ^ (perm + 0x9e3779b9 + (seed << 12) + (seed >> 4))) & (2**64 - 1)
            require(key not in files, 'duplicate stage hash')
            files[key] = item
        if re.fullmatch(r'g_0x[0-9a-f]{16}\.key', p.name) and item.file_size == 1602:
            keys.append(item)
    require(len(roots) == 1 and keys and len(keys) <= 50000, 'unexpected cache layout')
    linked = {'gbuffer': set(), 'd16': set()}
    isolated = {'gbuffer': set(), 'zero_color': set()}
    for item in keys:
        k = z.read(item)
        version, kind, fs, a, b, vs, c = struct.unpack_from('<II5Q', k)
        require((version, kind) == (8, 0), 'wrong key version or kind')
        if not fs or not vs or a or b or c or k[328:330] != b'\x01\x01':
            continue
        n = struct.unpack_from('<I', k, 188)[0]
        if n == 5 and k[192:256] == GBUFFER:
            linked['gbuffer'].add((vs, fs))
            isolated['gbuffer'].add((fs,))
        elif n == 0:
            # Historical isolated population included *all* zero-color FS.
            isolated['zero_color'].add((fs,))
            # ZFormat=1 (D16), stencil=0. Ignore depth clamp.
            if k[348] & 7 == 1:
                linked['d16'].add((vs, fs))
    groups = {}
    paths = {}
    size = 0
    for mode, table in [('pairs', linked), ('single', isolated)]:
        for label, tuples in table.items():
            require(tuples, 'empty shader group')
            for ids in tuples:
                for ident in ids:
                    if ident in paths:
                        continue
                    require(ident in files, 'stage key with no module')
                    entry = files[ident]
                    size += entry.file_size
                    require(20 <= entry.file_size <= 16*1024**2 and size <= 512*1024**2,
                            'unexpected module size')
                    data = z.read(entry)
                    require(data[:4] == b'\x03\x02\x23\x07' and len(data) % 4 == 0, 'invalid SPIR-V')
                    paths[ident] = tmp / PurePosixPath(entry.filename).name
                    paths[ident].write_bytes(data)
            groups[mode, label] = sorted(tuple(paths[i] for i in ids) for ids in tuples)
    return groups


def compile_group(binary, label, entries):
    width = len(entries[0])
    cmd = [str(binary.resolve())]
    if label != 'gbuffer':
        cmd.append('--depth')
    if width == 2:
        cmd.append('--pairs')
    rows = []
    for offset in range(0, len(entries), 16):
        batch = entries[offset:offset+16]
        out = subprocess.check_output(cmd + [p for group in batch for p in group],
                                      text=True, timeout=180)
        lines = out.splitlines()
        require(len(lines) == len(batch)*2*width, 'incomplete compiler output')
        for i, line in enumerate(lines):
            row = {k: int(v) for k, v in (f.split('=') for f in line.split())}
            require(row.pop('sel') == (i // width) % 2 and set(row) == set(FIELDS),
                    'unexpected compiler output')
            rows.append(row)
    return rows


def stats(rows):
    cases = {r['case'] for r in rows}
    def count(fn):
        return len({r['case'] for r in rows if fn(r)})
    def waits(r, side):
        return r[side+'ss_wait'] + r[side+'sy_wait']
    def cost(r, side):
        return r[side+'IR3'] + waits(r, side)
    return dict(cases=len(cases),
                shorter=count(lambda r: r['new_IR3'] < r['old_IR3']),
                longer=count(lambda r: r['new_IR3'] > r['old_IR3']),
                more_wait=count(lambda r: waits(r,'new_') > waits(r,'old_')),
                more_slots_plus_wait=count(lambda r: cost(r,'new_') > cost(r,'old_')),
                more_regs=count(lambda r: r['new_regs'] > r['old_regs']),
                fewer_waves=count(lambda r: r['new_waves'] < r['old_waves']),
                more_spill=count(lambda r: r['new_spill'] > r['old_spill']),
                slots=[sum(r[s+'IR3'] for r in rows) for s in ('old_', 'new_')],
                waits=[sum(waits(r,s) for r in rows) for s in ('old_', 'new_')])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('cache', 'reference', 'candidate', 'output'):
        parser.add_argument(arg, type=Path)
    parser.add_argument('--check-local', type=Path, help='require identical candidate output')
    parser.add_argument('--previous', type=Path, help='optional preceding candidate, compare sel=1')
    parser.add_argument('--jobs', type=int, default=4)
    args = parser.parse_args()
    binaries = dict(old=args.reference, new=args.candidate)
    if args.check_local:
        binaries['local'] = args.check_local
    if args.previous:
        binaries['prev'] = args.previous
    result = {}
    combined = {'pairs': [], 'single': []}
    with tempfile.TemporaryDirectory() as d, ZipFile(args.cache) as z, ThreadPoolExecutor(args.jobs) as pool:
        groups = inputs(z, Path(d))
        futures = {(name, mode, label): pool.submit(compile_group, binary, label, entries)
                   for name, binary in binaries.items() for (mode, label), entries in groups.items()}
        for (mode, label), entries in groups.items():
            data = {name: futures[name,mode,label].result() for name in binaries}
            if args.check_local:
                require(data['local'] == data['new'], 'local compiler differs')
            stages = ['VS','FS'] if mode == 'pairs' else ['FS']
            w = len(stages)
            for i in range(len(entries)):
                for j, stage in enumerate(stages):
                    pos = 2*w*i+j
                    row = dict(case=f'{label}-{i+1:03d}', stage=stage)
                    for name in ('old', 'new', 'prev'):
                        if name in data:
                            raw = data[name][pos if name == 'old' else pos+w]
                            row.update({name+'_'+k: raw[k] for k in FIELDS})
                    combined[mode].append(row)
    args.output.mkdir(parents=True, exist_ok=True)
    for mode, rows in combined.items():
        with (args.output/(mode+'.csv')).open('w', newline='') as f:
            writer = csv.DictWriter(f, fieldnames=list(rows[0]), lineterminator='\n')
            writer.writeheader()
            writer.writerows(rows)
        summary = result[mode] = dict(all_stages=stats(rows))
        for stage in sorted({r['stage'] for r in rows}):
            selected = [r for r in rows if r['stage'] == stage]
            summary[stage] = stats(selected)
            if args.previous:
                prev = [dict(r, **{'old_'+k: r['prev_'+k] for k in FIELDS}) for r in selected]
                summary[stage+'_vs_previous'] = stats(prev)
        for label in sorted({r['case'].split('-')[0] for r in rows}):
            summary[label] = stats([r for r in rows if r['case'].startswith(label+'-')])
    result['checked_local'] = bool(args.check_local)
    (args.output/'summary.json').write_text(json.dumps(result, indent=2)+'\n')
    for mode in combined:
        print(mode, result[mode]['all_stages'])


if __name__ == '__main__':
    main()
