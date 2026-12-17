#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
import unittest
from five import FORMAT, project
from joint import joint
from report import PASSES


def case(n, pre=0):
    return dict(vs='0x0000000000000001_0', fs=f'0x0000000000000002_{n}',
                old_IR3=80, old_ss_wait=5, old_sy_wait=15, old_pre=0,
                new_IR3=n, new_ss_wait=5, new_sy_wait=15, new_pre=pre)


def window(fmt, ms):
    return (f'GPU profile: 16.5 ms\n  {ms} ms/frame 1.0/frame pass {fmt} '
            'vs 0000000000000001 ps 0000000000000002\n')


class Joint(unittest.TestCase):
    def test_warmup_format_and_worst_permutation(self):
        log=window(FORMAT,8)*5+window(FORMAT,2)+window(next(iter(PASSES)),2)
        result=project([case(60),case(68,2)],log)
        self.assertEqual(result['windows'],2)
        self.assertEqual(result['changed_ms'],1)
        self.assertAlmostEqual(result['if_all_eligible_ms'],.05)

    def test_unmodified_permutation(self):
        self.assertEqual(project([case(60),case(80)],window(FORMAT,2)*6)
                         ['if_all_eligible_ms'],0.)

    def test_different_reference_and_rejected_trials(self):
        a=dict(windows=2,half_exposure_ms=.6)
        b=dict(windows=2,half_exposure_ms=.07)
        base=[dict(ER8_to_candidate=a,ER12_to_candidate=b)]
        extra=dict(trial='guarded',profiles=[dict(windows=2,if_all_eligible_ms=.01)])
        bound=[dict(ER8_to_ER14_ms=.6,hypothetical_zero_ss_sy_ms=1.1)]
        row=joint(base,extra,bound)[0]
        self.assertAlmostEqual(row['combined_if_eligible_vs_ER8_ms'],.61)
        self.assertAlmostEqual(row['combined_if_eligible_vs_ER12_ms'],.08)
        self.assertAlmostEqual(row['remaining_vs_ER8_ms'],.39)
        self.assertAlmostEqual(row['fraction_of_primary_waits_needed_without_five'],.8)
        for change in (dict(trial='wide'), dict(profiles=[]), dict(profiles=[dict(windows=1)])):
            with self.assertRaises(ValueError):
                joint(base,{**extra,**change},bound)


if __name__=='__main__':
    unittest.main()
