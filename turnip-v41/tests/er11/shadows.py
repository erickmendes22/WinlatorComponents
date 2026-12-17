#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Probe shadow priority in an isolated x86-64 host link. Trusted inputs only."""
from argparse import ArgumentParser
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile
import csv
import os
import shlex
import subprocess
import sys
import tarfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'validation'))
from replay import inputs, require, stats

# Insert a test-only switch in a temporary copy. No debug flags in the driver.
ANCHOR = """      if (shadow && (shadow == 3 ? !(bd->sy_delay || bd->ss_delay)
                                : n->max_delay < 16))
         continue;"""
TRIAL = """      if (shadow) {
         int t = atoi(getenv("ER11_THRESHOLD"));
         if (t && (shadow == 3 ? !(bd->sy_delay || bd->ss_delay)
                              : n->max_delay < (unsigned)t))
            continue;
      }"""


def compile_probe(directory, mesa, archive):
    with tarfile.open(archive, 'r:gz') as f:
        f.extractall(directory, filter='data')
    (directory/'mesa').symlink_to(mesa.resolve(), target_is_directory=True)
    post = (mesa/'src/freedreno/ir3/ir3_postsched.c').read_text()
    require(post.count(ANCHOR) == 1, 'review scheduler before instrumenting')
    (directory/'post.c').write_text(post.replace(ANCHOR, TRIAL))
    flags = [s for s in shlex.split((directory/'host.flags').read_text())
             if not s.startswith('-std=')]
    flags += ['-O2', '-ffunction-sections', '-fdata-sections']
    def run(*argv):
        subprocess.run(argv, cwd=directory, check=True)
    run('g++', '-std=c++17', '-I'+str(ROOT), '-c', ROOT/'test_er11_ir3.cpp',
        '-o', 'host.o', *flags)
    run('gcc', '-std=gnu11', '-Imesa/src/freedreno/ir3', '-Igenerated/src/freedreno/ir3',
        '-c', 'post.c', '-o', 'post.o', *flags)
    run('ar', 'd', 'host.a', 'ir3_postsched.c.o')
    run('g++', '-Wl,--gc-sections', 'host.o', 'post.o', 'host.a',
        '-lz', '-lzstd', '-lm', '-pthread', '-ldl', '-o', 'probe')


def capture(exe, groups, threshold):
    output = []
    for mode, label in [('pairs','d16'),('single','zero_color')]:
        entries = groups[mode,label]
        width = len(entries[0])
        cmd = [exe, '--depth'] + (['--pairs'] if width == 2 else [])
        for offset in range(0, len(entries), 16):
            batch = entries[offset:offset+16]
            lines = subprocess.check_output(cmd + [p for paths in batch for p in paths],
                            env=dict(os.environ, ER11_THRESHOLD=str(threshold)),
                            text=True, timeout=180).splitlines()
            require(len(lines) == len(batch)*2*width, 'truncated replay')
            for i, line in enumerate(lines[2*width-1::2*width]):
                row = dict((k, int(v)) for k,v in (x.split('=') for x in line.split()))
                require(row.pop('sel') == 1, 'wrong variant')
                output.append(dict(case=f'{label}-{offset+i+1:03d}', **row))
    return output


def main():
    p = ArgumentParser(description=__doc__)
    for name in ('mesa','archive','cache','output'):
        p.add_argument(name, type=Path)
    args = p.parse_args()
    with TemporaryDirectory() as tmp:
        root = Path(tmp)
        compile_probe(root, args.mesa, args.archive)
        with ZipFile(args.cache) as z:
            groups = inputs(z,root)
        with ThreadPoolExecutor(3) as pool:
            controls = list(pool.map(lambda n: capture(root/'probe', groups, n), [0,14,16,18]))
    results = []
    for threshold, trial in zip((14,16,18),controls[1:]):
        rows = []
        for a,b in zip(controls[0],trial,strict=True):
            require(a['case'] == b['case'] and a.keys() == b.keys(), 'changed population')
            require(all(a[k] == b[k] for k in ('kill','outputs','buffers')), 'changed IO')
            row = dict(case=a['case'])
            for prefix, raw in [('old_',a), ('new_',b)]:
                row.update({prefix+k:v for k,v in raw.items() if k != 'case'})
            rows.append(row)
        for group in ('d16','zero_color'):
            data = [r for r in rows if r['case'].startswith(group)]
            result = stats(data)
            print(threshold, group, result)
            for key in ('more_regs','longer','more_wait','fewer_waves','more_spill'):
                require(not result[key], f'{threshold}/{group} regression in {key}')
        results.extend(dict(threshold=threshold, **r) for r in rows)
    with args.output.open('x', newline='') as f:
        w = csv.DictWriter(f, fieldnames=list(results[0]), lineterminator='\n')
        w.writeheader()
        w.writerows(results)


if __name__ == '__main__':
    main()
