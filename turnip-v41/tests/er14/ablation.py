#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Isolate ER14 passes in the Linux fixture, with the original ER13 control."""
import argparse
import csv
import json
import shlex
import subprocess
import tarfile
from pathlib import Path
import tempfile
from zipfile import ZipFile
from audit import HERE, inputs, require
from replay import FIELDS, compile_group

ROOT = HERE.parents[1]


def select(table):
    return {k: v for k, v in table.items() if v['stage']=='FS' and
            any(v['prev_'+f]!=v['new_'+f] for f in FIELDS)}


def run(mesa, bundle, cache, replay, dest):
    with (replay/'pairs.csv').open() as f:
        rows = select({v['case']:v for v in csv.DictReader(f) if v['stage']=='FS'})
    with ZipFile(cache) as z:
        groups = inputs(z,dest)
    with tarfile.open(bundle) as archive:
        archive.extractall(dest,filter='data')
    (dest/'mesa').symlink_to(mesa.resolve(),target_is_directory=True)
    ir3 = mesa/'src/freedreno/ir3'
    flags = [f for f in shlex.split((dest/'host.flags').read_text()) if not f.startswith('-std=')]
    flags = ['-I'+str(ROOT), '-Imesa/src/freedreno/ir3', '-Igenerated/src/freedreno/ir3',
             '-O2','-ffunction-sections','-fdata-sections'] + flags

    def call(*arguments):
        subprocess.run(arguments,cwd=dest,check=True)
    call('ar','d','host.a','ir3_nir.c.o','ir3_postsched.c.o')
    call('g++','-std=c++17',*flags,'-c',ROOT/'test_er11_ir3.cpp','-o','test.o')
    nir = (ir3/'ir3_nir.c').read_text()
    post = (ir3/'ir3_postsched.c').read_text()
    for token, text in [('er14_balance_mask(s)',nir),('OPT(s, er14_shadow_polarity);',nir),
                        ('if (ctx->v->shader_options.cutout_samples == ER14_BALANCED_MASK)',post)]:
        require(text.count(token)==1,'unexpected Mesa source')
    report = {}
    for mode in ('control','shadow','balance','joint'):
        n,p = nir,post
        if mode in ('control','shadow'):
            n = n.replace('er14_balance_mask(s)','false')
        if mode in ('control','balance'):
            n = n.replace('OPT(s, er14_shadow_polarity);','')
        if mode == 'balance':
            p = p.replace('if (ctx->v->shader_options.cutout_samples == ER14_BALANCED_MASK)',
                          'if (false)')
        for name, source in [('nir',n),('post',p)]:
            (dest/(name+'.c')).write_text(source)
            call('gcc','-std=gnu11',*flags,'-c',name+'.c','-o',name+'.o')
        call('g++','-Wl,--gc-sections','test.o','nir.o','post.o','host.a',
             '-lz','-lzstd','-lm','-pthread','-ldl','-o','probe')
        for label in ('gbuffer','d16'):
            subset = [(f'{label}-{i:03d}',pair) for i,pair in enumerate(groups['pairs',label],1)
                      if f'{label}-{i:03d}' in rows]
            require(subset,'missing sample')
            data = compile_group(dest/'probe',label,[pair for _,pair in subset])
            for index,(key,_) in enumerate(subset):
                row = rows[key]
                current = data[4*index+3]
                if mode in ('control','joint'):
                    side = 'prev_' if mode=='control' else 'new_'
                    require(all(current[k]==int(row[side+k]) for k in FIELDS), 'mismatch '+key)
                report.setdefault(key,{})[mode] = [current['IR3'],current['ss_wait']+
                        current['sy_wait'],current['pre'],current['regs'],current['waves']]
    return report


if __name__=='__main__':
    p = argparse.ArgumentParser(description=__doc__)
    for k in ('mesa','bundle','cache','replay'):
        p.add_argument(k,type=Path)
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as d:
        print(json.dumps(run(args.mesa,args.bundle,args.cache,args.replay,Path(d)),indent=2))
