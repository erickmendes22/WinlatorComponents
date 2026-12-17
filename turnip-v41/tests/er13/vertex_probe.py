#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Rejected VS experiments. Local host compiler only. Requires trusted inputs."""
from concurrent.futures import ThreadPoolExecutor
from itertools import product
import argparse
import json
import os
from pathlib import Path
import shlex
import subprocess as sp
import tarfile
import tempfile
from zipfile import ZipFile
from report import ROOT, inputs, require

HERE = Path(__file__).resolve().parent
LAB = """
   if (s->info.stage == MESA_SHADER_VERTEX) {
      if (getenv("JOIN")) join_adjacent(s);
      if (getenv("SINK")) nir_opt_sink(s,atoi(getenv("SINK")));
      if (getenv("MOVE")) nir_opt_move(s,atoi(getenv("MOVE")));
   }
"""


def link(d, mesa, bundle):
    with tarfile.open(bundle) as tar:
        tar.extractall(d, filter='data')
    (d/'mesa').symlink_to(mesa.resolve(), target_is_directory=True)
    flags = [f for f in shlex.split((d/'host.flags').read_text()) if not f.startswith('-std=')]
    flags = ['-I'+str(ROOT), '-I'+str(HERE), '-Imesa/src/freedreno/ir3',
             '-Igenerated/src/freedreno/ir3', '-O2', '-ffunction-sections', '-fdata-sections'] + flags
    source = (mesa/'src/freedreno/ir3/ir3_nir.c').read_text()
    anchor = '   /* The address pass above'
    require(source.count(anchor)==1, 'expected ER13 IR3')
    source = source.replace(anchor,LAB+anchor).replace('#include "er13_shader.h"',
                '#include "er13_shader.h"\n#include "adjacent_probe.h"')
    (d/'probe.c').write_text(source)
    cpp = (ROOT/'test_er11_ir3.cpp').read_text().replace('for (unsigned k=0;k<2;++k)',
        'for (unsigned k=1;k<2;++k)').replace('compile_stage(c,f,k,depth,n,fb);','')
    (d/'probe.cpp').write_text(cpp)
    def run(*cmd):
        sp.run(cmd,cwd=d,check=True)
    run('ar','d','host.a','ir3_nir.c.o')
    run('gcc','-std=gnu11',*flags,'-c','probe.c','-o','nir.o')
    run('g++','-std=c++17',*flags,'-c','probe.cpp','-o','probe.o')
    run('g++','-Wl,--gc-sections','probe.o','nir.o','host.a','-lz','-lzstd','-lm','-pthread','-ldl','-o','probe')
    return d/'probe'


def execute(exe, pairs, **opts):
    env = {k:v for k,v in os.environ.items() if k not in ('JOIN','REVERSE','MOVE','SINK')}
    env.update({k:str(v) for k,v in opts.items()})
    argv = [str(exe),'--pairs']+[str(x) for pair in pairs for x in pair]
    lines = sp.check_output(argv,env=env,text=True,timeout=180).splitlines()
    require(len(lines)==len(pairs), 'unexpected output')
    results = []
    for line in lines:
        v = {k:int(x) for k,x in (item.split('=') for item in line.split())}
        results.append((v['IR3'],v['ss_wait']+v['sy_wait'],v['pre'],v['regs'],-v['waves'],v['spill']))
    return results


def diff(old, new):
    delta = [[b-a for a,b in zip(x,y)] for x,y in zip(old,new) if x!=y]
    return dict(changed=len(delta), slots=sum(d[0] for d in delta), waits=sum(d[1] for d in delta),
                slower=sum(d[0]+d[1]>0 for d in delta),
                any_metric_worse=sum(max(d)>0 for d in delta))


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('mesa','bundle','cache'):
        parser.add_argument(name,type=Path)
    args=parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp, ZipFile(args.cache) as z:
        d=Path(tmp)
        groups=inputs(z,d)
        exe=link(d,args.mesa,args.bundle)
        pairs=groups['pairs','gbuffer']
        require(len(pairs)==252, 'expected the same cache as the experiment')
        five=[pairs[i-1] for i in (7,8,42,78,86)]
        base=execute(exe,five)
        opts=[0,2,4,8,10,12,14,15,65536,65538,65540,65544,65550,65551]
        def test(t):
            return diff(base,execute(exe,five,SINK=t[0],MOVE=t[1]))
        with ThreadPoolExecutor(4) as pool:
            cases=list(pool.map(test,product(opts,opts)))
        print(json.dumps(dict(cases=len(cases),improved=sum(bool(c['changed']) and
                not c['any_metric_worse'] for c in cases))))
        for label in ('gbuffer','d16'):
            pairs=groups['pairs',label]
            base=execute(exe,pairs)
            for o in [dict(JOIN=1),dict(JOIN=1,REVERSE=1)]:
                print(label, o, diff(base,execute(exe,pairs,**o)))


if __name__ == '__main__':
    main()
