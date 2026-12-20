import unittest

import combat_breakdown as parts


class BreakdownTest(unittest.TestCase):
    def test_native_complete_intervals(self):
        rows = [f'CombatTiming {t} {t + 1000} 20 0 high=23000000/99' for t in range(4500, 15500, 1000)]
        data = parts.native(rows + ['CombatLock 4500 123 11', 'CombatLock 5500 1ac 9'], 0)
        self.assertEqual(data.steps, 180)
        self.assertAlmostEqual(data.milliseconds['high'] / data.steps, 1.15)
        self.assertEqual(data.locks, {0x1AC: 9})
        self.assertEqual(data.calls['high'], 891)
        for bad in [rows[:-3], rows[:3] + rows[4:], rows + rows[3:4], [x.replace('20 0', '20 2') for x in rows]]:
            with self.assertRaises(ValueError):
                parts.native(bad, 0)

    def test_classic_worst_step_is_not_the_sum_of_inclusive_times(self):
        rows = [
            f'Timed spike: step 100.000 ms ending at tick {i * 1000000} - high 70.000 ms (1 call, longest 70.000), '
            'team 40.000 ms (7 calls, longest 11.000),'
            for i in range(50, 151)
        ]
        data = parts.classic(rows, 0)
        self.assertEqual(data.steps, 100)
        self.assertEqual(data.calls['team'], 700)
        self.assertEqual(data.worst[0], 100)
        self.assertEqual(data.worst[1]['team'], (40, 7))
        with self.assertRaises(ValueError):
            parts.classic(rows[10:], 0)
