#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""ER8 workload projection. Inputs below are aggregates, never device evidence for ER11."""
from argparse import ArgumentParser
from pathlib import Path
from typing import NamedTuple
from statistics import mean
import json
import math
from performance import fingerprint

class Window(NamedTuple):
    fps: float
    interval: float
    gap: float
    ordered: float
    submit: float
    writes: float
    pushes: float
    gbuffer: float
    demote_labels: float
    hdr: float
    compute: float

# ER8 / 0.2.14 / 720p. Four complete high-load windows, no compiles.
# Time of the four labels with observed demotes is excluded from LRZ credit.
BASE = (
    Window(55.4,18.82,.774,.494,90,31293.3,1894.3,8.550,5.358,.518,1.163),
    Window(54.2,18.85,.346,.491,85,31838.6,1950.0,8.404,5.147,.542,1.157),
    Window(53.4,19.32,.186,.489,106,32282.6,2020.5,8.464,4.976,.531,1.221),
    Window(54.8,19.08,.903,.510,98,30568.3,1922.8,8.216,4.955,.565,1.194),
)

class Assumptions(NamedTuple):
    ssbo_share: float
    ns_per_pair_saved: float
    full_direct_share: float
    copy_gbps: float
    cpu_exposed: float
    lrz_eligible: float
    lrz_saved: float
    hdr_eligible: float
    hdr_saved: float
    compute_saved: float

# Sensitivity assumptions, not confidence intervals. Runs 30/31 on x86-64
# saved 3.471/3.426 ns per pair. Use half the lower result for the base case.
# Unknown hit rates can be zero. No credit for shader precision, VRS, KGSL,
# driver timestamps or savings in packet words without a timing model.
SCENARIOS = {
    'low': Assumptions(0,0,0,30,0,0,0,0,0,0),
    'central': Assumptions(.5,1.713,.5,20,.5,.25,.10,.25,.15,.02),
    'high': Assumptions(.75,3.471,.85,10,.8,.75,.25,.75,.40,.06)
}

def project(w, a):
    paired = w.writes * a.ssbo_share * a.ns_per_pair_saved / 1e6
    # Count one avoided staging copy, using the current layout width.
    staged = w.writes * (1 + a.ssbo_share) * 64 * a.full_direct_share
    cpu = paired + staged / (a.copy_gbps * 1e6)
    idle = min(w.gap, cpu * a.cpu_exposed)
    lrz = max(0., w.gbuffer - w.demote_labels) * a.lrz_eligible * a.lrz_saved
    hdr = w.hdr * a.hdr_eligible * a.hdr_saved
    compute = w.compute * a.compute_saved
    saved = idle + lrz + hdr + compute
    # Display FPS and sampled GPU interval have different clocks. Project
    # them separately. No addition of nested CPU waits to GPU time.
    return dict(cpu_raw=cpu, gap=idle, lrz=lrz, hdr=hdr, compute=compute,
                saved_ms=saved, interval_ms=w.interval-saved,
                display_ms=1000/w.fps-saved, ordered_ms=w.ordered, submit_us=w.submit)

def summary(rows):
    result = {k:mean(r[k] for r in rows) for k in rows[0]}
    result['fps'] = min(60.,1000/result['display_ms'])
    return result

def meets(rows):
    return len(rows)==len(BASE) and all(
        all(type(r[k]) in (int,float) and math.isfinite(r[k]) and r[k]>=0
            for k in ('display_ms','interval_ms','ordered_ms','submit_us'))
        and 0<r['display_ms']<=1000/60 and 0<r['interval_ms']<=16.67
        and r['ordered_ms']<.30 and 0<r['submit_us']<90 for r in rows)

def estimate():
    rows={k:[project(w,a) for w in BASE] for k,a in SCENARIOS.items()}
    return dict(kind='projection', base='0bc216af9ac2846bd6b539c310a0cfee1edee306',
                source=fingerprint(), scenarios={k:summary(v) for k,v in rows.items()},
                central_windows=rows['central'], eligible=meets(rows['central']))

def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('--release', action='store_true')
    parser.add_argument('--github-output',type=Path)
    args=parser.parse_args()
    result=estimate()
    print(json.dumps(result,indent=2,allow_nan=False))
    if args.github_output:
        with args.github_output.open('a') as out:
            print('eligible='+str(result['eligible']).lower(),file=out)
    if args.release and not result['eligible']:
        raise SystemExit('ER8 forecast below target. Android build skipped.')

if __name__=='__main__':
    main()
