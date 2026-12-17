#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Five live attachments. Offline only, without any credit towards release."""
import argparse
import json
import re
import shlex
import subprocess
import tarfile
import tempfile
from pathlib import Path
from zipfile import ZipFile
from ablation import ROOT
from audit import inputs, require
import replay
from report import LINE

FORMAT = ('1280x720 [A2B10G10R10UnormPack32 R8G8B8A8Unorm R8G8B8A8Srgb '
          'R8G8Unorm R16G16B16A16Sfloat ] depth D32SfloatS8Uint')


def project(rows, log):
    blocks=re.split(r'^GPU profile: (?=\d)',log,flags=re.M)[6:]
    require(blocks,'missing windows')
    table={}
    for row in rows:
        key=row['vs'][2:18],row['fs'][2:18]
        a,b=[sum(row[s+'_'+k] for k in ('IR3','ss_wait','sy_wait')) for s in ('old','new')]
        penalty=max(0,row['new_pre']-row['old_pre'])
        table[key]=min(table.get(key,1.),(a-b-penalty)/max(a,1))
    changed=0.
    saved=0.
    for block in blocks:
        for ms,fmt,vs,fs in LINE.findall(block):
            gain=table.get((vs,fs),0.)
            if fmt==FORMAT and gain:
                changed+=float(ms)
                saved+=.5*float(ms)*gain
    return dict(windows=len(blocks),changed_ms=changed/len(blocks),
                if_all_eligible_ms=saved/len(blocks))


def run(mesa, bundle, cache, dest, trial):
    saved = replay.GBUFFER
    try:
        replay.GBUFFER = saved[:24] + bytes.fromhex('0380000405000000 cc81000405060700') + bytes(24)
        with ZipFile(cache) as z:
            groups = inputs(z,dest)
    finally:
        replay.GBUFFER = saved
    with tarfile.open(bundle) as archive:
        archive.extractall(dest,filter='data')
    (dest/'mesa').symlink_to(mesa.resolve(),target_is_directory=True)
    flags = [f for f in shlex.split((dest/'host.flags').read_text()) if not f.startswith('-std=')]
    flags = ['-I'+str(ROOT), '-Imesa/src/freedreno/ir3', '-Igenerated/src/freedreno/ir3',
             '-O2','-ffunction-sections','-fdata-sections'] + flags
    src = (ROOT/'test_er11_ir3.cpp').read_text()
    for old,new in [('er6_prune_fs(fs,depth?255:24);','if (depth) er6_prune_fs(fs,255);'),
                    ('k&&!depth?er11_opt_cutout(f):0','k&&!depth?er14_five_exports(f):0'),
                    ('if (sel && fs->info.stage==MESA_SHADER_FRAGMENT && !depth)', 'if (false)'),
                    ('if (sel && fs->info.stage==MESA_SHADER_VERTEX)', 'if (false)')]:
        require(src.count(old)==1,'unexpected fixture')
        src=src.replace(old,new)
    if trial=='wide':
        src=src.replace('er14_five_exports(f)','er11_saturate_exports(f)')
    elif trial=='no-rg':
        header=(ROOT/'er11_sat.h').read_text()
        header=header.replace('samples != 12 || rg != 3','samples != 12')
        header=header.replace('er11_saturate_exports<true>(s)','er11_saturate_exports(s)')
        (dest/'trial.h').write_text(header)
        src=src.replace('#include "er11_sat.h"','#include "trial.h"')
    (dest/'five.cpp').write_text(src)
    subprocess.run(['g++','-std=c++17',*flags,'-Wl,--gc-sections','five.cpp','host.a',
                    '-lz','-lzstd','-lm','-pthread','-ldl','-o','probe'],cwd=dest,check=True)
    result = {}
    for mode in ('pairs','single'):
        items=groups[mode,'gbuffer']
        rows=replay.compile_group(dest/'probe','gbuffer',items)
        width=len(items[0])
        cases=[]
        for i,paths in enumerate(items):
            batch=rows[2*width*i:2*width*(i+1)]
            if width==2:
                require(batch[0]==batch[2], 'unexpected VS change')
            a,b=batch[width-1],batch[-1]
            require(all(a[k]==b[k] for k in ('kill','buffers','outputs')), 'interface changed')
            if trial=='guarded' and b['lanes']:
                require(b['outputs']==5 and b['pre']<=a['pre'], 'outputs or preamble')
            cases.append(dict(case=str(i),vs=paths[0].stem if width==2 else None,fs=paths[-1].stem,**{'old_'+k:v for k,v in a.items()},
                              **{'new_'+k:v for k,v in b.items()}))
        summary=replay.stats(cases)
        if trial=='guarded':
            for metric in ('longer','more_wait','more_regs','fewer_waves','more_spill'):
                require(summary[metric]==0,mode+': '+metric)
            require(summary['shorter']>0, 'no change in '+mode)
        result[mode]=dict(summary=summary,rows=cases)
    return result


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    for key in ('mesa','bundle','cache'):
        ap.add_argument(key,type=Path)
    ap.add_argument('logs',nargs='*',type=Path)
    ap.add_argument('--trial',choices=('wide','no-rg','guarded'),default='guarded')
    args=ap.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        report=run(args.mesa,args.bundle,args.cache,Path(tmp),args.trial)
        report['trial']=args.trial
        report['profiles']=[project(report['pairs']['rows'],p.read_text(errors='replace'))
                            for p in args.logs]
        print(json.dumps(report,indent=2,allow_nan=False))
