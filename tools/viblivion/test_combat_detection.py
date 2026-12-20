import unittest

import combat_detection as detection


class DetectionReportTest(unittest.TestCase):
    def line(self, t, pc=16, calls=4):
        return f'DetectionLookup {t} {t + 1000} 20 {pc} {calls} 2 50 21 2 1 32 1 10 1 0 0 0'

    def test_complete_seconds_only_and_steps_counted_once(self):
        lines = [self.line(t, pc) for t in range(4500, 15500, 1000) for pc in (16, 20)]
        steps, rows = detection.window(detection.read(lines), 0)
        self.assertEqual(steps, 180)
        self.assertEqual(rows[16]['calls'], 36)
        self.assertEqual(rows[20]['deepest'], 21)
        self.assertEqual(rows[20]['same_nodes'], 288)
        self.assertEqual(rows[20]['older_nodes'], 90)

    def test_prediction_failures_remain_visible(self):
        lines = [self.line(t) + ' 2 21 1' for t in range(5000, 15000, 1000)]
        steps, rows = detection.window(detection.read(lines), 0)
        self.assertEqual(steps, 200)
        self.assertEqual(rows[16]['recent'], 20)
        self.assertEqual(rows[16]['recent_nodes'], 210)
        self.assertEqual(rows[16]['recent_wrong'], 10)
        with self.assertRaises(ValueError):
            detection.read([lines[0], self.line(6000)])

    def test_bad_samples_outside_the_window_do_not_pass_silently(self):
        lines = [self.line(t) for t in range(5000, 15000, 1000)]
        for suffix in (' 0 1', ' 1 0'):
            with self.assertRaises(ValueError):
                detection.read(lines + [self.line(15000)[:-4] + suffix])

    def test_step_count_must_agree_across_callers(self):
        with self.assertRaises(ValueError):
            detection.read([self.line(5000), self.line(5000, 33).replace(' 20 33 ', ' 21 33 ')])

    def test_bad_windows(self):
        lines = [self.line(t) for t in range(5000, 15000, 1000)]
        for bad in (
            lines[1:4],
            lines[:5] + lines[6:],
            lines + lines[-1:],
            lines + ['DetectionLookup 6000 7000 1'],
            [s.replace(' 0 0 0', ' 0 2 0') for s in lines],
        ):
            with self.assertRaises(ValueError):
                detection.window(detection.read(bad), 0)
