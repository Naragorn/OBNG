import unittest

import combat_stop as stop


class StopTest(unittest.TestCase):
    def test_check_requires_actual_results_and_no_mismatch(self):
        row = 'StopStep 2 0 1000 10000000 0/0/0/0/0/0/0/0/0 3/2/6/4/2/0/0/0/0'
        self.assertEqual(stop.parse([row])[0].b.skipped, 2)
        for damaged in [
            row.replace('2/0/0/0/0', '2/1/0/0/0'),
            row.replace('/4/2/0', '/4/5/0'),
            row.replace('3/2/6', '3/0/0'),
            row.replace('3/2/6', '3/4/6'),
            row.replace('3/2/6/4/2', '3/0/0/0/0'),
            row.replace('2 0 1000', '2 1 1000'),
        ]:
            with self.assertRaises(ValueError):
                stop.parse([damaged])

    def test_timing_validates_attempt_order_and_partitions(self):
        a = '1/0/0/0/0/0/10/30/30'
        b = '1/1/7/6/3/0/3/7/7'
        z = '0/0/0/0/0/0/0/0/0'
        rows = [f'StopStep 3 0 1000 10000000 {a} {z}', f'StopStep 3 1 1010 10000000 {z} {b}']
        parsed = stop.parse(rows)
        self.assertAlmostEqual(stop.totals(parsed, 'b')['ms'], 0.0007)
        self.assertAlmostEqual(stop.totals(parsed, 'a')['team_ms'], 0.001)
        for damaged in [
            rows[::-1],
            rows * 2,
            rows[:1],
            [rows[0], rows[1].replace('3/7/7', '8/7/7')],
            [rows[0], rows[1].replace('3/7/7', '3/7/9')],
            [s.replace('StopStep 3', 'StopStep 4') for s in rows],
        ]:
            with self.assertRaises(ValueError):
                stop.parse(damaged)
