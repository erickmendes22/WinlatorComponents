#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Test the comparison code or check an ER11 private replay against the model."""
import csv
from pathlib import Path
import sys
import unittest
from replay import require, stats

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import estimate


def verify(path):
    tables = {}
    for group, counts in [('pairs', {'gbuffer':252, 'd16':50}),
                          ('single', {'gbuffer':205, 'zero_color':47})]:
        with (path/(group+'.csv')).open() as f:
            rows = [{k: v if k in ('case', 'stage') else int(v) for k, v in r.items()}
                    for r in csv.DictReader(f)]
        stages = ['VS','FS'] if group == 'pairs' else ['FS']
        expected = [(f'{name}-{i+1:03d}', stage) for name,n in counts.items()
                    for i in range(n) for stage in stages]
        require([(r['case'], r['stage']) for r in rows] == expected, 'unexpected case list')
        tables[group] = rows
        summary = stats(rows)
        for metric in ('longer', 'more_slots_plus_wait', 'fewer_waves', 'more_spill'):
            require(summary[metric] == 0, group+' regression in '+metric)
        print(group, summary)
    # These anonymous row indices refer only to this exact sorted snapshot.
    fragments = {r['case']:r for r in tables['pairs'] if r['stage']=='FS'}
    groups = [('gbuffer',[159]), ('gbuffer',[25]), ('gbuffer',[7,8,42,78,86]),
              ('gbuffer',[59]), ('gbuffer',[45,46,67]), ('d16',[14,16,17,30,31,34,42]),
              ('d16',[15])]
    model = estimate.EXPORT_AB + estimate.EXTRA_AB
    debit = (0,) * len(estimate.EXPORT_AB) + estimate.PREAMBLE_COST
    require(len(model) == len(groups) == len(debit), 'model label count')
    for (name, ids), expected, pre in zip(groups, model, debit):
        for i in ids:
            row = fragments[f'{name}-{i:03d}']
            def metric(*keys):
                return tuple(sum(row[p+k] for k in keys) for p in ('old_', 'new_'))
            actual = (metric('IR3'), metric('ss_wait','sy_wait'), metric('waves'))
            require(actual == expected, 'stale forecast input '+row['case'])
            require(max(0,row['new_pre']-row['old_pre']) == pre, 'preamble '+row['case'])
    print('PASS seven linked FS groups, including preamble costs')


class Metrics(unittest.TestCase):
    def test_saved_queue_controls(self):
        import subprocess
        checker = Path(__file__).resolve().parents[1]/'tests/er11/verify.py'
        subprocess.run([sys.executable, '-B', checker], check=True)

    def test_counts(self):
        r = dict(case='a', old_IR3=100, new_IR3=90, old_ss_wait=5, new_ss_wait=6,
                 old_sy_wait=0, new_sy_wait=1, old_regs=7, new_regs=9,
                 old_waves=16, new_waves=16, old_spill=0, new_spill=0)
        x = stats([r, r, dict(r,case='b',new_IR3=109,new_waves=8,new_spill=1)])
        self.assertEqual([x[k] for k in ('cases','shorter','longer','more_wait',
                         'more_slots_plus_wait','fewer_waves','more_spill')], [2,1,1,2,1,1,1])
        self.assertEqual(x['slots'],[300,289])

    def test_decorations(self):
        import struct
        from audit_io import inspect
        def op(code, *args):
            return [((len(args)+1)<<16) | code, *args]
        words = ([0x07230203,0,0,8,0] + op(71,1,11,18) + op(71,2,11,22)
                 + op(71,3,30,4) + op(71,4,17) + op(59,5,1,1) + op(59,5,2,3)
                 + op(59,5,3,3) + op(59,5,4,1) + op(5380))
        flags = inspect(struct.pack('<%dI' % len(words), *words))
        for key in ('sample_id','sample_qualifiers','frag_depth','color_locations',
                    'mrt_3_or_4','discard_ops'):
            self.assertEqual(flags[key], 1)
        with self.assertRaises(ValueError):
            inspect(struct.pack('<6I',0x07230203,0,0,8,0,0))

    def test_parser(self):
        from replay import inputs, GBUFFER, SUFFIX
        import tempfile
        import struct
        from zipfile import ZipFile
        from io import BytesIO
        data = BytesIO()
        folder = 'synthetic' + SUFFIX + '/'
        with ZipFile(data, 'w') as z:
            for s in (1,2,3):
                z.writestr(folder+f'0x{s:016x}_0.spv', struct.pack('<5I',0x07230203,0,0,0,0))
            for j in range(3):
                key = bytearray(1602)
                def h(s):
                    return s ^ (0x9e3779b9 + (s << 12) + (s >> 4))
                struct.pack_into('<II5Q', key, 0, 8, 0, h(1+j%2), 0, 0, h(3), 0)
                key[328:330] = b'\1\1'
                key[348] = (9,13,15)[j]
                if j==2:
                    key[188] = 5
                    key[192:256] = GBUFFER
                z.writestr(folder+f'g_0x{j:016x}.key',key)
        with tempfile.TemporaryDirectory() as d, ZipFile(data) as z:
            found = inputs(z, Path(d))
            self.assertEqual(len(found['pairs','gbuffer']), 1)
            self.assertEqual(len(found['pairs','d16']), 1)
            self.assertEqual(len(found['single','zero_color']), 2)


if __name__ == '__main__':
    if len(sys.argv)==2:
        verify(Path(sys.argv[1]))
    else:
        unittest.main()
