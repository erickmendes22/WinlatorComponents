#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Boolean truth tables. The native tests additionally check the NIR matcher."""
import itertools
import math
import struct
import unittest


def f32(bits):
    return struct.unpack('<f',struct.pack('<I',bits))[0]


class Equivalence(unittest.TestCase):
    def test_mask(self):
        for a,b,c in itertools.product((False,True),repeat=3):
            original = a or (b or c)
            changed = c or (a or b)
            self.assertEqual(original,changed)
            self.assertEqual(not original,not changed)

    def test_unordered(self):
        # Inverting an ordered comparison would mishandle NaN. Keep the
        # original results of the comparisons even on unordered inputs.
        values = [0.,-0.,math.inf,-math.inf,math.nan,-1.,1.,.5,
                  f32(1),f32(0x3effffff),f32(0x3f000001),f32(0x7fc00001)]
        for x,y,z,w in itertools.product(values,repeat=4):
            a = x!=0 and y<.5
            b = z<w
            c = not (w>=1 or y>=.5)
            self.assertEqual(a or (b or c),c or (a or b))

    def test_shadow(self):
        for edge,x,k in itertools.product((False,True),repeat=3):
            initial = not ((not x) if edge else k)
            result = x if edge else not k
            self.assertEqual(initial,result)


if __name__=='__main__':
    unittest.main()
