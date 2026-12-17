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



class Projection(unittest.TestCase):
    def test_no_double_count(self):
        from estimate import BASE, SCENARIOS, project
        for w in BASE:
            low,mid,high = [project(w, a) for a in SCENARIOS.values()]
            self.assertEqual(low['saved_ms'],0)
            self.assertLess(mid['saved_ms'],high['saved_ms'])
            for row in (low,mid,high):
                self.assertLessEqual(row['gap'],min(row['cpu_raw'],w.gap))
                self.assertAlmostEqual(row['saved_ms'],sum(row[k] for k in ('gap','hdr','compute','lrz','exports','opaque','shadow')))
                self.assertAlmostEqual(row['display_ms'] + row['saved_ms'],1000/w.fps)
                self.assertAlmostEqual(row['interval_ms'] + row['saved_ms'],w.interval)
                self.assertLessEqual(row['lrz'],w.gbuffer-w.demote_labels)
                self.assertLessEqual(row['exports'],w.demote_labels)
                self.assertAlmostEqual(row['gpu_active_saved_ms'],row['saved_ms']-row['gap'])
                self.assertEqual(row['ordered_ms'],w.ordered)
                self.assertEqual(row['submit_us'],w.submit)

    def test_shadow_and_opaque(self):
        from estimate import BASE, EXTRA_MS, EXTRA_REDUCTIONS, SCENARIOS, project
        self.assertEqual(len(EXTRA_MS),len(BASE))
        self.assertEqual(len(EXTRA_REDUCTIONS),3)
        self.assertAlmostEqual(EXTRA_REDUCTIONS[1],1-125/206)
        a=SCENARIOS['central']
        for w,(opaque,d1,d2) in zip(BASE,EXTRA_MS):
            r=project(w,a)
            self.assertAlmostEqual(r['lrz'],(w.gbuffer-w.demote_labels-opaque)*a.lrz_eligible*a.lrz_saved)
            self.assertTrue(0 < r['opaque'] <= opaque*a.export_exposed)
            self.assertTrue(0 < r['shadow'] <= (d1+d2)*a.export_exposed)
            self.assertLess(w.gbuffer+d1+d2+w.hdr+w.compute+w.gap,w.interval)

    def test_ir3_work(self):
        from estimate import BASE, LABEL_MS, REDUCTIONS, work_fraction, export_work
        self.assertEqual(len(BASE),len(LABEL_MS))
        self.assertEqual(len(REDUCTIONS),4)
        for w in BASE:
            self.assertTrue(0 < export_work(w) < w.demote_labels)
        self.assertEqual(work_fraction((90,80),(15,26),(32,32)),0)
        self.assertEqual(work_fraction((90,80),(15,10),(32,24)),0)
        self.assertEqual(work_fraction((90,95),(50,0),(32,32)),0)
        self.assertAlmostEqual(work_fraction((100,90),(10,0),(32,32)),.1)

    def test_estimate_release(self):
        from estimate import BASE, meets
        from unittest.mock import patch
        row=dict(display_ms=16.66,interval_ms=16.67,ordered_ms=.29,submit_us=89,gpu_active_saved_ms=1.,cpu_raw=.01)
        rows=[row.copy() for w in BASE]
        self.assertTrue(meets(rows))
        self.assertFalse(meets(rows[:-1]))
        self.assertFalse(meets([{} for _ in BASE]))
        self.assertFalse(meets(None))
        # Slower ER8 queue timings and sub-60 FPS do not block a test package.
        self.assertTrue(meets([dict(row,display_ms=18.4,interval_ms=19.1,
                                    ordered_ms=.51,submit_us=106) for w in BASE]))
        for stalls in [(55,55),(55,56),(55,-1)]:
            with patch('estimate.shader_waits',return_value=stalls):
                self.assertFalse(meets(rows))
        for k,v in [('interval_ms',0),('ordered_ms',-1),('submit_us',0),
                    ('submit_us',float('nan')),('display_ms',-1),
                    ('gpu_active_saved_ms',.999),('gpu_active_saved_ms',True),
                    ('cpu_raw',0),('cpu_raw',float('inf'))]:
            self.assertFalse(meets(rows[:-1]+[dict(row,**{k:v})]))


if __name__ == '__main__':
    unittest.main()
