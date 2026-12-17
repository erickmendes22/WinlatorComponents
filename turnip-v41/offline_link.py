#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Collect Mesa's host-only static dependencies to rerun shader experiments locally."""
from pathlib import Path
import shlex
import subprocess
import tarfile

target = 'src/freedreno/vulkan/er11_ir3'
rules = subprocess.check_output(['ninja','-t','commands',target], text=True).splitlines()
args = shlex.split(next(x for x in rules if 'test_er11_ir3.cpp' in x and ' -c ' in x))
# Keep only build defines and Mesa source/build includes, no host environment.
flags = []
for arg in args:
    if arg.startswith(('-D','-std=','-m','-U')):
        flags.append(arg)
    elif arg.startswith('-I'):
        d = Path(arg[2:]).resolve()
        if d.is_relative_to(Path.cwd()):
            flags.append('-I'+str(Path('generated') / d.relative_to(Path.cwd())))
        elif '/mesa/' in str(d):
            flags.append('-I'+str(Path('mesa') / str(d).split('/mesa/',1)[1]))
        elif d.name=='mesa':
            flags.append('-Imesa')
Path('host.flags').write_text(shlex.join(flags)+'\n')
libs = [x for x in shlex.split(rules[-1]) if x.endswith('.a') and x.startswith('src/')]
assert libs and any('ir3' in x for x in libs)
script = 'create host.a\n' + ''.join('addlib '+x+'\n' for x in libs) + 'save\nend\n'
subprocess.run(['ar','-M'],text=True,input=script,check=True)
with tarfile.open('../ir3-static.tar.gz','w:gz') as out:
    for f in ('host.flags','host.a'):
        out.add(f)
    for sub in ('src','include'):
        for p in Path(sub).rglob('*'):
            if p.is_file() and p.suffix in ('.h','.hpp','.inc'):
                out.add(p,arcname='generated/'+str(p))
