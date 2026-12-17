#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
import itertools
import math
import unittest
from report import PASSES, profile
from estimate import candidate_ok


class Checks(unittest.TestCase):
    def test_shadow_identity(self):
        for x, other, alpha, keep in itertools.product(
                (0, 1, 2, 0x80000000, 0xffffffff),
                (0, 1, 3, 0xffffffff), (False,True), (False,True)):
            branch = not (x != 0 and alpha)
            old = int(keep) if branch else (other if x == 0 else 1)
            new = keep if branch else True
            self.assertEqual(old == 0, not new)

    def test_no_double_count(self):
        a, b = 'a'*16, 'b'*16
        tag = ('gbuffer',a,b)
        line = f'  2.000 ms/frame  3.0/frame  pass {next(iter(PASSES))} vs {a} ps {b}\n'
        head = 'GPU profile: 23 ms\n'
        log = (head+line)*5+head+line+'GPU hot PS labels 12 ms\n'+head+line.replace(b,a)
        score = profile(log, {tag:0.25})
        self.assertEqual(score['windows'], 2)
        self.assertEqual(score['full_exposure_ms'], .25)
        self.assertEqual(profile(log, {tag:-.25})['full_exposure_ms'], -.25)
        self.assertEqual(profile(log, {})['full_exposure_ms'], 0)

    def test_evidence(self):
        good = dict(source='x', fragment_projection_ms=1., replay_passed=True,
                    wait_reduction=True, cpu_gain_preserved=True)
        self.assertTrue(candidate_ok(good,'x'))
        self.assertFalse(candidate_ok(good,'y'))
        for field in good:
            self.assertFalse(candidate_ok({k:v for k,v in good.items() if field != k},'x'))
        for val in (None, 0.99999, float('inf'), math.nan, True):
            self.assertFalse(candidate_ok(dict(good, fragment_projection_ms=val),'x'))


if __name__ == '__main__':
    unittest.main()
