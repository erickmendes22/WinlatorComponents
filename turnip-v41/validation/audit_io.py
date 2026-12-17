#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Read direct SPIR-V decorations in the private sample and compare fixture exports."""
from collections import Counter, defaultdict
import csv
from pathlib import Path
import struct
import sys
import tempfile
from zipfile import ZipFile
from replay import inputs, require


def inspect(data):
    words = struct.unpack('<%dI' % (len(data)//4), data)
    var, decorations = {}, defaultdict(list)
    demote, pos = 0, 5
    while pos < len(words):
        n, op = divmod(words[pos], 65536)
        require(n > 0 and pos+n <= len(words), 'bad instruction')
        operands = words[pos+1:pos+n]
        if op == 71:  # OpDecorate
            decorations[operands[0]].append(operands[1:])
        elif op == 59:  # OpVariable
            var[operands[1]] = operands[2]
        elif op in (252,4416,5380):
            demote += 1
        elif op in (74,75):  # group decoration
            raise ValueError('grouped decorations need a full decoder')
        elif op == 72 and operands[2] in (11,17,30):
            raise ValueError('member IO needs a full decoder')
        pos += n
    flags = Counter()
    flags['discard_ops'] = demote
    for ident, storage in var.items():
        for item in decorations[ident]:
            if storage == 1:
                if item == (17,):
                    flags['sample_qualifiers'] += 1
                if item in ((11,18), (11,19), (11,20)):
                    flags['sample_builtins'] += 1
                    flags[{18:'sample_id',19:'sample_position',20:'sample_mask'}[item[1]]] += 1
            if storage == 3:
                if item == (11,22):
                    flags['frag_depth'] += 1
                if item[0] == 30:
                    flags['color_locations'] += 1
                    flags['mrt_3_or_4'] += int(item[1] in (3,4))
    return flags


def main(cache, pairs):
    with tempfile.TemporaryDirectory() as tmp, ZipFile(cache) as z, open(pairs) as f:
        groups = inputs(z, Path(tmp))
        rows = {r['case']:r for r in csv.DictReader(f) if r['stage']=='FS'}
        require(len(rows) == sum(len(v) for k,v in groups.items() if k[0]=='pairs'), 'case count')
        for label in ('gbuffer','d16'):
            stats = Counter()
            for n, (_, path) in enumerate(groups['pairs',label], 1):
                name = f'{label}-{n:03d}'
                row = rows[name]
                flags = inspect(path.read_bytes())
                if flags['frag_depth']:
                    print(name, 'FragDepth')
                for k in ('color_locations','mrt_3_or_4','sample_builtins',
                          'sample_id','sample_position','sample_mask',
                          'sample_qualifiers','frag_depth','discard_ops'):
                    stats[k] += int(flags[k] > 0)
                for side in ('old_','new_'):
                    exports = int(row[side+'outputs'])
                    stats[side+'kill_cases'] += int(row[side+'kill'])
                    stats[side+'output_count'] += exports
                    expected = flags['frag_depth'] + (3 if label == 'gbuffer' else 0)
                    require(exports == expected, 'inspect exports for '+name)
            print(label, 'pairs', n, dict(stats))


if __name__ == '__main__':
    main(*sys.argv[1:])
