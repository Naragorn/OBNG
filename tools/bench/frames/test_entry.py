import unittest

import entry
import frames


MARKS = {'there': 100, 'wave50': 1000, 'opening50': 11000}


def rows(offset=0):
    return [frames.Frame(t-3, t, 64 if t >= 3200 else 0, 64 if t >= 3200 else 0, 0)
            for t in range(900+offset, 10200, 100)]


def select(trace, tick=3150, marks=MARKS):
    return entry.select(trace, 1000, marks, 64, tick)


class EntryTest(unittest.TestCase):
    def test_exact_bounds(self):
        result = select(rows(), tick=3200)
        self.assertEqual(len(result.spawn), 30)
        self.assertEqual(len(result.settled), 60)
        self.assertEqual(result.spawn[0][0].end, 1000)
        self.assertEqual(result.spawn[-1][1].end, 4000)
        self.assertEqual(result.settled[-1][1].end, 10000)
        self.assertEqual(result.dispatch[1].end, result.first)
        self.assertTrue(result.held)
        self.assertEqual(entry.detail(result.dispatch, 1000, 1000),
                         '2200.000 100.000 3.000 97.000 64 64')

    def test_straddling_interval_counted_once(self):
        trace = [r for r in rows(7) if not 3800 < r.end < 4160]
        result = select(trace)
        self.assertEqual(result.spawn[-1][1].end, 4207)
        self.assertEqual(result.settled[0][0], result.spawn[-1][1])
        self.assertEqual(result.first, 3207)
        self.assertEqual(result.dispatch[1].end, 3207)
        selected = [b.end for a, b in result.spawn + result.settled]
        self.assertEqual(selected, [r.end for r in trace if 1000 < r.end <= 10000])

    def test_changing_either_counter_including_brackets(self):
        for tick in (3907, 4007, 5007, 10007):
            for field in ('active', 'targeting'):
                trace = [r._replace(**{field: 63}) if r.end == tick else r for r in rows(7)]
                self.assertFalse(select(trace).held)

    def test_no_full_sample_and_early_sample(self):
        result = select(rows(), tick=3550)
        self.assertEqual(result.first, 3200)  # before the one-time command
        result = select([r._replace(active=0) for r in rows()])
        self.assertIsNone(result.first)
        self.assertFalse(result.held)

    def test_reject_menu_preexisting_and_missing_intervals(self):
        base = rows()
        for bad in ([], base[2:], base[:-2], [base[0], base[-1]],
                    [r._replace(active=1) if r.end == 1000 else r for r in base],
                    [r._replace(menu=1) if r.end == 10000 else r for r in base]):
            with self.assertRaises(ValueError):
                select(bad)

    def test_no_late_command_or_extra_screenshot(self):
        for tick in (999, 1000, 4000, 5000):
            with self.assertRaises(ValueError):
                select(rows(), tick=tick)
        for marks in (dict(MARKS, opening50=10000), dict(MARKS, extra=4500)):
            with self.assertRaises(ValueError):
                select(rows(), marks=marks)


if __name__ == '__main__':
    unittest.main()
