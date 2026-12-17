# SPDX-License-Identifier: MIT
import unittest
from performance import accepted, extract, fingerprint, passes

SAMPLE = """Submissions over 5.0 s: 180/s, vkQueueSubmit 80 us each, next command buffer 0 us each
Frame stats: 60.0 FPS, worst frame 17.4 ms (vblank 480 Hz); 0 shader/pipeline compiles, 0.0 ms; GPU thread 4.24 us/draw, 1917 draws/frame
Elden completion ordered-signal: 1.00 waits/frame, 0.100 elapsed-ms/frame, 0.024 on-CPU-ms/frame
GPU profile: 16.60 ms/sampled display interval over 19 samples
GPU profile quality: stride 1/16, window 5.01 s, valid 19, discarded 0, dropped marks 0
GPU load G-buffer: 7.287 ms/sample, 101.0 segments/sample
"""


class Gate(unittest.TestCase):
    def test_parse(self):
        self.assertTrue(passes(extract(SAMPLE * 3)))
        self.assertFalse(passes(extract(SAMPLE * 2)))
        self.assertFalse(passes(extract((SAMPLE * 3).replace('1917','900'))))
        self.assertFalse(passes(extract((SAMPLE * 3).replace('101.0','50.0'))))
        self.assertFalse(passes(extract((SAMPLE * 3).replace('discarded 0','discarded 1'))))
        self.assertFalse(passes(extract(SAMPLE * 3 + SAMPLE.split('GPU profile:')[0])))
        self.assertFalse(passes(extract(SAMPLE + SAMPLE.replace('80 us','90 us') + SAMPLE)))
        self.assertFalse(passes(extract(SAMPLE * 3 + SAMPLE.replace('60.0 FPS','46.0 FPS'))))

    def test_thresholds(self):
        for k, v in [('ordered_ms',0.3),('submit_us',90),('interval_ms',16.68),
                     ('fps',59.9),('valid',0),('compiles',1),('fps',float('nan')),
                     ('ordered_ms',-1),('submit_us',None),('valid',True)]:
            with self.subTest(key=k,value=v):
                rows = extract(SAMPLE * 3)
                rows[1][k] = v
                self.assertFalse(passes(rows))

    def test_identity(self):
        record = dict(driver='ER11',source=fingerprint(), windows=extract(SAMPLE * 3))
        self.assertTrue(accepted(record))
        self.assertFalse(accepted(dict(record,driver='ER10')))
        self.assertFalse(accepted(dict(record,source='old')))
        self.assertFalse(accepted({}))


if __name__ == '__main__':
    unittest.main()
