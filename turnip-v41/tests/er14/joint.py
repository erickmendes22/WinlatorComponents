#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Combine disjoint pass formats. Do not use conditional gains for release."""
import argparse
import json
from math import isclose
from pathlib import Path
from audit import require


def joint(base, five, budget):
    require(five['trial']=='guarded','exploratory case')
    require(len(base)==len(five['profiles'])==len(budget)>0,'profile count')
    results=[]
    for core, extra, bound in zip(base,five['profiles'],budget):
        a,b=core['ER8_to_candidate'],core['ER12_to_candidate']
        require(a['windows']==b['windows']==extra['windows'],'window mismatch')
        x,y=a['half_exposure_ms'],b['half_exposure_ms']
        require(isclose(x,bound['ER8_to_ER14_ms'],abs_tol=1e-9),'weight mismatch')
        gain=extra['if_all_eligible_ms']
        headroom=bound['hypothetical_zero_ss_sy_ms']-x
        results.append(dict(windows=a['windows'],primary_vs_ER8_ms=x,
                            primary_vs_ER12_ms=y,five_conditional_ms=gain,
                            combined_if_eligible_vs_ER8_ms=x+gain,
                            combined_if_eligible_vs_ER12_ms=y+gain,
                            remaining_vs_ER8_ms=max(0,1-x-gain),
                            fraction_of_primary_waits_needed_without_five=(
                                max(0,1-x)/headroom if headroom>0 else None)))
    return results


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for f in ('sensitivity','five','budget'):
        parser.add_argument(f,type=Path)
    args=parser.parse_args()
    print(json.dumps(joint(*(json.loads(f.read_text()) for f in
           (args.sensitivity,args.five,args.budget))),indent=2,allow_nan=False))
