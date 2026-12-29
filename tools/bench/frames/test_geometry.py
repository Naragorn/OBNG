import unittest

import frames
import geometry
import matched
from test_matched import trace


def fight(step=100, rate=1000):
    hz, rows, marks, size = trace(step, rate)
    return hz, [r._replace(targeting=50, objects=100, triangles=20000,
                           batches=300, pass_triangles=60000) for r in rows], marks, size


class GeometryTest(unittest.TestCase):
    def test_entire_budget_in_each_part(self):
        def span(outside, swap):
            return frames.Frame(0, 100, 0, 0, 0), frames.Frame(100+outside, 100+outside+swap, 0, 0, 0)
        data = [span(0, 10), span(6, 4), span(4, 7), span(10, 10),
                span(1, 11), span(11, 1), span(11, 12)]
        counts = geometry.budget_counts(data, 600)
        self.assertEqual(counts, dict(met=2, sum=2, swap=1, outside=1, both=1))
        self.assertEqual(sum(counts.values()), len(data))
        self.assertEqual(len(data)-counts['met'], frames.summarize(data, 600, 60)['over'])
        # A non-integral number of ticks per budget must not round up.
        self.assertEqual(geometry.budget_counts([span(0, 11)], 659), {'swap': 1})
        for rows, hz in (([], 600), (data, 0), ([span(-1, 5)], 600), ([span(3, 0)], 600)):
            with self.assertRaises(ValueError):
                geometry.budget_counts(rows, hz)

    def test_format_and_stride(self):
        rows = [r._replace(triangles=0xffffffff) for r in fight()[1][2:7]]
        payload = b''.join(frames.SCENE_ROW.pack(*r) for r in rows)
        def pack(tag, stride, count=3):
            return frames.HEADER.pack(tag, stride, 5, 1000, count, 0) + payload
        self.assertEqual(frames.decode(pack(b'OBNGFR02', 48)), (1000, rows[:3]))
        for data in (pack(b'OBNGFR02', 32), pack(b'OBNGFR01', 48), pack(b'OBNGFR02', 48, 6),
                     pack(b'OBNGFR02', 48)[:-1], pack(b'OBNGFR03', 48)):
            with self.assertRaises(ValueError):
                frames.decode(data)

    def test_attribution_and_strict_trace_pairs(self):
        a, b = fight(), fight(50, 1200)
        # 3000 brackets the first second, 4000 ends its final interval.
        a[1][31] = a[1][31]._replace(objects=1)
        a[1][41] = a[1][41]._replace(batches=500)
        total, groups, kept, good = geometry.select(a, b, 50, 5)
        self.assertEqual((total, groups['combat'], len(good)), (8, 8, 7))
        self.assertNotIn(('return50', 3), good)
        self.assertIn(('return50', 4), good)
        self.assertEqual([len(s) for s in kept['similar']], [70, 168])
        self.assertEqual(geometry.means(kept['similar'][0]), (100, 20000, 300, 60000))
        self.assertEqual(geometry.means(kept['combat'][0]), (100, 20000, 302.5, 60000))
        a[1][41] = a[1][41]._replace(targeting=49)
        self.assertEqual(geometry.select(a, b, 50, 5)[1]['combat'], 6)
        for key in ('objects', 'triangles', 'batches', 'pass_triangles'):
            changed = fight()
            changed[1][38] = changed[1][38]._replace(**{key: 999999})
            self.assertEqual(geometry.select(changed, b, 50, 5)[1]['similar'], 7)

    def test_smaller_denominator_and_refusal(self):
        for x, y in ((100, 105), (105, 100)):
            self.assertTrue(geometry.comparable([x], [y], 5))
            self.assertFalse(geometry.comparable([x], [y], 4.99))
        self.assertFalse(geometry.comparable([0], [0], 5))
        for tolerance in (-1, float('nan'), float('inf'), 101):
            with self.assertRaises(ValueError):
                geometry.comparable([2], [2], tolerance)
        with self.assertRaises(ValueError):
            geometry.means([])
        old = trace()
        old[1][:] = [r._replace(targeting=50) for r in old[1]]
        with self.assertRaises(ValueError):
            geometry.select(old, fight(), 50, 5)
        with self.assertRaises(ValueError):
            matched.select(old, fight())
        with self.assertRaises(ValueError):
            matched.four_runs([old, old, fight(), old], 50)
        self.assertFalse(geometry.select(fight(), fight(), 64, 5)[3])

    def test_reverse_series_checks_every_clock_and_count(self):
        runs = [fight(step) for step in (100, 50, 25, 20, 10, 5)]
        self.assertEqual(geometry.reverse_pairs(runs), [(0, 5), (1, 4), (2, 3)])
        self.assertEqual(geometry.reverse_pairs(runs[:4]), [(0, 3), (1, 2)])
        # The final control shortens the last turn. A lost attacker
        # on the boundary of the first turn excludes two more seconds.
        runs[-1][2]['check50'] -= 1000
        runs[3][1][201] = runs[3][1][201]._replace(targeting=49)
        total, groups, kept, good = geometry.select_many(runs, 50, 5)
        self.assertEqual((total, groups['combat'], len(good)), (7, 5, 5))
        self.assertEqual(list(map(len, kept['similar'])), [50, 100, 200, 250, 500, 1000])
        self.assertEqual(sum(view == 'rear' for view, _ in good), 1)
        for wrong in (runs[:2], runs[:5], runs + runs, [*runs[:3], fight(rate=1200)]):
            with self.assertRaises(ValueError):
                geometry.reverse_pairs(wrong)

    def test_widest_difference_decides_in_either_order(self):
        runs = [fight() for _ in range(4)]
        # Both endpoints are within 5% of the first run, but not of each other.
        for i, count in ((1, 96), (3, 104)):
            rows = runs[i][1]
            rows[32:42] = [r._replace(objects=count) for r in rows[32:42]]
        for order in (runs, runs[::-1]):
            _, groups, kept, good = geometry.select_many(order, 50, 5)
            self.assertEqual((groups['combat'], len(good)), (8, 7))
            self.assertNotIn(('return50', 3), good)
            self.assertTrue(all(len(pairs) == 70 for pairs in kept['similar']))
        for wrong in ([], runs[:1], [*runs, trace()], [*runs, (*runs[0][:3], 'other')]):
            with self.assertRaises(ValueError):
                geometry.select_many(wrong, 50, 5)
        with self.assertRaises(ValueError):
            geometry.select_many(runs, 64, float('nan'))
