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
# Exclude all separately modeled G-buffer labels from LRZ credit.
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
    export_exposed: float

# Sensitivity assumptions, not confidence intervals. Runs 30/31 on x86-64
# saved 3.471/3.426 ns per pair. Use half the lower result for the base case.
# Unknown hit rates can be zero. No credit for shader precision, VRS, KGSL,
# driver timestamps or savings in packet words without a timing model.
SCENARIOS = {
    'low': Assumptions(0,0,0,30,0,0,0,0,0,0,0),
    'central': Assumptions(.5,1.713,.5,20,.5,.25,.10,.25,.15,.02,.50),
    'high': Assumptions(.75,3.471,.85,10,.8,.75,.25,.75,.40,.06,1.)
}

# A840 fixture linked using the actual VS/FS permutations. Columns
# correspond to LABEL_MS. The VS is checked independently but gets no
# time credit. Only the linked FS contributes to the projected savings.
# IR3 instruction slots include inserted NOPs. To avoid credit for code
# scheduled into more stalls, cap each gain by the variant with the IR3
# soft delay estimates included. No direct conversion of slots to clocks.
# Each row stores (old, new) for slots, estimated stalls and max waves.
EXPORT_AB = (
    ((300, 211), (88, 75), (32, 32)),
    ((301, 218), (77, 55), (32, 32)),
    ((300, 211), (88, 75), (32, 32)),
    ((274, 248), (85, 73), (32, 32)),
)

def work_fraction(inst, stalls, waves):
    a,b=inst
    if waves[1]<waves[0]:
        return 0.
    return max(0., min(1-b/a, 1-(b+stalls[1])/(a+stalls[0])))

REDUCTIONS = tuple(work_fraction(*row) for row in EXPORT_AB)

# Per-label shares of the same G-buffer windows, identical column order
# as the local A840 experiment. Keep shader binaries and cache metadata local.
LABEL_MS = (
    (1.413,1.838,1.671,.436), (1.592,1.658,1.482,.415),
    (1.519,1.587,1.398,.472), (1.575,1.496,1.439,.445),
)

# Each row is one additional, disjoint ER8 pass label per window.
# First is the opaque G-buffer. The other two are D16 shadow fragments.
# Sum only displayed segments. Unlisted segments are not extrapolated.
EXTRA_MS = (
    (1.579, .497+.448, .475),
    (1.442, .607, .520),
    (1.501, .667, .571),
    (1.661, .645, .521),
)
EXTRA_AB = (
    ((147,132), (28,19), (32,32)),
    ((206,124), (134,79), (32,32)),
    ((134,85), (96,57), (32,32)),
)
# Debit increased preamble slots as if paid on every invocation.
# No credit for preamble savings, better register use or smaller binaries.
PREAMBLE_COST = (0,1,0)
EXTRA_REDUCTIONS = tuple(work_fraction((inst[0],inst[1]+cost),stalls,waves)
                         for (inst,stalls,waves),cost in zip(EXTRA_AB,PREAMBLE_COST))

# Count reduced work separately from any CPU or inter-submit benefit.
# A sensitivity model only. The same exposure applies across all windows.
def export_work(w):
    labels = LABEL_MS[BASE.index(w)]
    if len(labels) != len(REDUCTIONS) or not math.isclose(sum(labels),w.demote_labels):
        raise ValueError('unmatched G-buffer workload')
    return sum(t*r for t,r in zip(labels,REDUCTIONS))

def project(w, a):
    paired = w.writes * a.ssbo_share * a.ns_per_pair_saved / 1e6
    # Count one avoided staging copy, using the current layout width.
    staged = w.writes * (1 + a.ssbo_share) * 64 * a.full_direct_share
    cpu = paired + staged / (a.copy_gbps * 1e6)
    idle = min(w.gap, cpu * a.cpu_exposed)
    extra = EXTRA_MS[BASE.index(w)]
    if len(extra) != len(EXTRA_REDUCTIONS) or len(EXTRA_AB) != len(PREAMBLE_COST):
        raise ValueError('unmatched opaque/shadow workload')
    opaque = extra[0] * EXTRA_REDUCTIONS[0] * a.export_exposed
    shadow = sum(t*r for t,r in zip(extra[1:],EXTRA_REDUCTIONS[1:])) * a.export_exposed
    lrz = max(0., w.gbuffer - w.demote_labels - extra[0]) * a.lrz_eligible * a.lrz_saved
    hdr = w.hdr * a.hdr_eligible * a.hdr_saved
    compute = w.compute * a.compute_saved
    exports = export_work(w) * a.export_exposed
    active = lrz + hdr + compute + exports + opaque + shadow
    saved = idle + active
    # Display FPS and sampled GPU interval have different clocks. Project
    # them separately. No addition of nested CPU waits to GPU time.
    return dict(cpu_raw=cpu, gap=idle, lrz=lrz, hdr=hdr, compute=compute,
                exports=exports, opaque=opaque, shadow=shadow, gpu_active_saved_ms=active,
                saved_ms=saved, interval_ms=w.interval-saved,
                display_ms=1000/w.fps-saved, ordered_ms=w.ordered, submit_us=w.submit)

def summary(rows):
    result = {k:mean(r[k] for r in rows) for k in rows[0]}
    result['fps'] = min(60.,1000/result['display_ms'])
    return result

def shader_waits():
    # Static SS + SY estimates, one linked fragment per modeled pass.
    # These counts carry no additional time credit in the projection.
    return tuple(sum(stalls[i] for _,stalls,_ in EXPORT_AB + EXTRA_AB) for i in (0,1))

def meets(rows):
    # Android test package. The ER8 queue timings are frozen reference
    # values. The optional device report has its own checks in performance.py.
    if not isinstance(rows, list) or not all(isinstance(r,dict) for r in rows):
        return False
    before,after = shader_waits()
    return 0 <= after < before and len(rows)==len(BASE) and all(
        all(type(r.get(k)) in (int,float) and math.isfinite(r[k]) and r[k]>=0
            for k in ('display_ms','interval_ms','ordered_ms','submit_us','gpu_active_saved_ms','cpu_raw'))
        and r['gpu_active_saved_ms']>=1 and r['cpu_raw']>0
        and r['display_ms']>0 and r['interval_ms']>0 and r['submit_us']>0
        for r in rows)

def candidate_ok(report, source):
    # ER11's static model failed to reproduce its projected millisecond
    # in the ER8/ER12 device comparison. Never reuse that credit.
    if not isinstance(report, dict) or report.get('source') != source:
        return False
    saved = report.get('fragment_projection_ms')
    return (type(saved) in (float, int) and math.isfinite(saved) and saved >= 1.0
            and report.get('replay_passed') is True
            and report.get('wait_reduction') is True
            and report.get('cpu_gain_preserved') is True)


def estimate():
    rows={k:[project(w,a) for w in BASE] for k,a in SCENARIOS.items()}
    path = Path(__file__).with_name('tests')/'er14'/'evidence.json'
    evidence = json.loads(path.read_text()) if path.exists() else {}
    return dict(kind='historical ER8 projection', base='0bc216af9ac2846bd6b539c310a0cfee1edee306',
                source=fingerprint(), scenarios={k:summary(v) for k,v in rows.items()},
                linked_fs_waits_er8_er11=shader_waits(),
                central_windows=rows['central'], historical_eligible=meets(rows['central']),
                candidate=evidence, eligible=candidate_ok(evidence, fingerprint()))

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
        raise SystemExit('Current evidence does not establish the target. Android build skipped.')

if __name__=='__main__':
    main()
