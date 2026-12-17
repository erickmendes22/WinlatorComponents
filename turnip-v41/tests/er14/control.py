#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Paired Daedalus 0.2.20 reports. Usage: python3 control.py ER8.log candidate.log.
Requires numpy and scipy. All time columns in ms except submit and sync in us.
The unit is a reporting window. GPU and frame windows are NEVER paired by index.
"""
import re, sys
from pathlib import Path
from collections import Counter
import numpy as np
from scipy.optimize import linear_sum_assignment

def records(data, pattern):
    return [tuple(map(float,m.groups())) for m in re.finditer(pattern,data,re.M)]

def parse(path):
    log=Path(path).read_text(errors='replace')
    blocks=re.split('^Frame stats: ',log,flags=re.M)
    rows=[{} for _ in blocks[1:]]
    def add(names, pattern, skip=0):
        keys=names.split()
        values=records(log,pattern)
        if names=="submit maxSubmit":
            assert all(len(records(block,pattern))==1 for block in blocks[:-1])
            values=values[:len(rows)]
        assert len(values)+skip==len(rows),(keys,len(values),len(rows))
        for row,v in zip(rows[skip:],values):
            assert len(keys)==len(v)
            row.update(zip(keys,v))
    add('fps worst comp draw',r'^Frame stats: ([\d.]+) FPS, worst frame ([\d.]+) ms .*?; (\d+) shader/pipeline compiles.*? (\d+) draws/frame')
    add('median p99 slow',r'^Frame pacing: median ([\d.]+) ms.*?p99 ([\d.]+) ms, (\d+) frames over')
    add('submit maxSubmit',r'^Submissions over .*?vkQueueSubmit (\d+) us.*?max both (\d+) us')
    add('sync maxSync',r'^Recording syncs .*? (\d+) us each \(max (\d+)\)')
    add('signal cpuSignal',r'^Elden completion ordered-signal: .*? ([\d.]+) elapsed-ms/frame, ([\d.]+) on-CPU')
    add('shadow depth gbuffer color',r'^Elden draw coverage/frame: shadow ([\d.]+).*?other depth ([\d.]+).*?G-buffer ([\d.]+).*?other color ([\d.]+)')
    add('writes',r'^Elden descriptor recording: .*? ([\d.]+) writes/frame')
    add('cpu',r'^Elden CPU execution process: ([\d.]+) on-CPU-ms/frame',1)
    add('acquireWait',r'^ER84 acquire checks=\d+ waits=(\d+)')
    if 'ER218 immediate ' in log: add('eligible copied',r'^ER218 immediate .*?eligible=(\d+) copied=(\d+)',2)
    switches=[]
    for i,(row,block) in enumerate(zip(rows,blocks[1:]),1):
        row['id']=i
        if 'ER218 matched slowdown' in block: switches.append(i)
        if i>5:
            c=row.get('copied',0)/max(row.get('eligible',1),1)
            row['mode']=re.search(r'^ER220 profile=(\S+)',log,re.M)[1]
            assert 'Elden CPU execution process:' in block
            assert 'Elden completion ordered-signal:' in block
            assert 'Frame pacing:' in block
    print('windows',len(rows),'switch after',switches,'thermal status counts',
          Counter(re.findall(r'^App CPU Game .*?thermalStatus=(\d+)',log,re.M)))
    print('stalls: next window, frame ms, thread CPU ms, kernel ms, preemptions, waits, host-copy ms')
    for i,block in enumerate(blocks[5:],6):
        for stall in records(block,r'^Stall: ([\d.]+) ms frame; GPU thread on CPU ([\d.]+) ms.*\n.*?kernel ([\d.]+) ms, (\d+) preempted, (\d+) waits\n.*?waiting for host copies ([\d.]+)'):
            print(i if i<=len(rows) else 'end',*stall)
    gpu=[]
    samples=records(log,r'^ER216 sampled GPU intervals: control=\d+ marks=\S+ active_est=([\d.]+) gap=([\d.]+) detailed=\d+ marks=\S+ active_est=([\d.]+) gap=([\d.]+)')
    groups=re.split('^GPU profile: (?=\\d)',log,flags=re.M)[1:]
    assert len(groups)==len(samples)
    for i,(g,v) in enumerate(zip(groups,samples),1):
        r=dict(zip('cActive cGap active gap'.split(),v))
        r['id']=i
        assert abs(float(g.split()[0])-r['active']-r['gap'])<.009
        assert re.search(r'valid \d+, discarded 0, dropped marks 0',g)
        for key,label in zip('depth gb color cs atlas'.split(),['depth only','G-buffer','other color','compute','shadow atlas 4096 D16']):
            a=records(g,'^GPU (?:load|detail) '+label+r': [\d.]+ ms/sample, ([\d.]+) segments/sample')
            r[key]=a[0][0] if a else 0.
        gpu.append(r)
    return [r for r in rows[5:] if not r['comp']],gpu[5:]

def match(x,y,keys,tol=.10,same=False):
    a,b=[np.array([[r[k] for k in keys.split()] for r in rs]) for rs in (x,y)]
    d=abs(a[:,None]-b)/np.maximum((a[:,None]+b)/2,1)
    cost=(d*d).sum(axis=-1)
    cost[d.max(axis=-1)>tol]=1e6
    if same:
        for i,u in enumerate(x):
            for j,v in enumerate(y):
                if u['mode']!=v['mode'] or u['mode']=='transition': cost[i,j]=1e6
    i,j=linear_sum_assignment(cost)
    return [(x[u],y[v]) for u,v in zip(i,j) if cost[u,v]<1e5]

def report(label,p,keys):
    print('\n',label,len(p))
    if not p:return
    print(' '.join(str(a['id'])+'-'+str(b['id']) for a,b in p))
    print('metric  ref  candidate  delta  median-delta  n-higher')
    for k in keys.split():
        a,b=np.array([[u[k],v[k]] for u,v in p]).T
        d=b-a
        print(k,*[round(float(n),4) for n in (a.mean(),b.mean(),d.mean(),np.median(d))],int((d>0).sum()))

(x,g),(y,h)=map(parse,sys.argv[1:3])
keys='draw shadow depth gbuffer color writes'
metrics='fps median p99 slow worst signal cpuSignal submit maxSubmit sync maxSync acquireWait cpu'
pairs=match(x,y,keys)
report('all',pairs,metrics)
report('same mode only, rematched',match(x,y,keys,same=True),metrics)

for t in [.05,.075,.12,.15]:
    report('tolerance '+str(t),match(x,y,keys,t),'fps p99 signal cpu submit')
for label,part in [('matched heavy',lambda a,b:min(a['draw'],b['draw'])>=1800),('matched lighter',lambda a,b:max(a['draw'],b['draw'])<1800)]:
    report(label,[(a,b) for a,b in pairs if part(a,b)],metrics)
for tol in [.05,.075,.10,.15]:
    report('GPU '+str(tol),match(g,h,'depth gb color cs atlas',tol),'active gap cActive cGap')
