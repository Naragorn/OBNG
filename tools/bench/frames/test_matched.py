import unittest

from frames import Frame
import matched


def trace(step=100, rate=1000):
    marks = {name: i * 8 * rate for i, name in enumerate(matched.VIEWS)}
    rows = [Frame(i-2, i, 48, 50, 0) for i in range(-step, 33 * rate, step)]
    return rate, rows, marks, '1280x800'


class MatchedTest(unittest.TestCase):
    def test_different_clocks_and_frame_rates(self):
        counts, groups, exact = matched.select(trace(), trace(100, 1200))
        self.assertEqual(len(exact), 8)
        self.assertEqual(counts['sameTargets'], counts['whole'])
        a, b = groups['sameTargets']
        self.assertEqual((len(a), len(b)), (80, 96))
        self.assertEqual(len(set(a)), 80)
        self.assertEqual((a[0][0].end, a[19][1].end), (3000, 5000))

    def test_target_or_total_change_at_shared_edge(self):
        b = trace()
        b[1][41] = Frame(3998, 4000, 47, 50, 0)
        counts, _, _ = matched.select(trace(), b)
        self.assertEqual((counts['whole'], counts['active50'], counts['sameTargets']), (8, 8, 6))
        b[1][41] = Frame(3998, 4000, 48, 49, 0)
        self.assertEqual(matched.select(trace(), b)[0]['active50'], 6)

    def test_bracketing_and_interval_assignment(self):
        b = trace(110)
        # 4070 brackets the end of one second and belongs to the next.
        b[1][38] = Frame(4068, 4070, 47, 49, 0)
        counts, groups, _ = matched.select(trace(), b)
        self.assertEqual(counts['active50'], 6)
        self.assertEqual(sum(pair[1].end == 4070 for pair in groups['whole'][1]), 1)

    def test_refusals(self):
        a = trace()
        with self.assertRaises(ValueError):
            matched.select(a, (*a[:3], 'other'))
        for i in (0, 1, 2, 3, 4):
            b = trace()
            if i == 0:
                b[2].pop('rear')
            elif i == 1:
                b[2]['rear'] = b[2]['front']
            elif i == 2:
                b[1][35] = Frame(3398, 3400, 48, 50, 1)
            elif i == 3:
                del b[1][30:50]
            else:
                del b[1][-20:]
            with self.assertRaises(ValueError):
                matched.select(a, b)

    def test_fixed_target_count_by_view(self):
        a, b = trace(), trace()
        self.assertFalse(matched.select(a, b, all_targeting=True)[2])
        for rows in (a[1], b[1]):
            rows[:] = [f._replace(active=64, targeting=64) for f in rows]
        counts, groups, exact = matched.select(a, b, 64, True, True)
        self.assertEqual(len(exact), 8)
        self.assertEqual(counts['active64'], 8)
        self.assertEqual([counts[v] for v in matched.VIEWS[:-1]], [2, 2, 2, 2])
        self.assertEqual(groups['sameTargets'][0], sum([groups[v][0] for v in matched.VIEWS[:-1]], []))
        b[1][41] = b[1][41]._replace(targeting=63)
        self.assertEqual(matched.select(a, b, 64, True, True)[0]['sameTargets'], 6)
        with self.assertRaises(ValueError):
            matched.select(a, b, 0)

    def test_four_runs(self):
        runs = [trace(step) for step in (100, 50, 25, 20)]
        for _, rows, _, _ in runs:
            rows[:] = [f._replace(targeting=50) for f in rows]
        total, accepted, kept = matched.four_runs(runs, 50)
        self.assertEqual((total, len(accepted)), (8, 8))
        self.assertEqual(list(map(len, kept)), [80, 160, 320, 400])
        runs[2][1][161] = runs[2][1][161]._replace(targeting=49)
        total, accepted, kept = matched.four_runs(runs, 50)
        self.assertEqual((total, len(accepted)), (8, 6))
        self.assertEqual(list(map(len, kept)), [60, 120, 240, 300])
        self.assertFalse(any(view == 'return50' for view, _ in accepted))
        runs[3][2]['check50'] -= 1000
        self.assertEqual(matched.four_runs(runs, 50)[0], 7)
        self.assertFalse(matched.four_runs(runs, 64)[1])
        for bad in (runs[:3], [*runs[:3], trace(rate=800)], [*runs[:3], (*runs[3][:3], 'other')]):
            with self.assertRaises(ValueError):
                matched.four_runs(bad, 50)

    def test_positions(self):
        text = ''.join(f'HandScript: mark {m} (t=0)\nRoomFollow: at the mark - not following, '
                       f'the feet at 1 -2 0.3, standing\n' for m in ('wave50', *matched.VIEWS))
        self.assertEqual(matched.positions(text)['rear'], (1., -2., .3))
        for bad in (text.replace('rear', 'other'), text+text, text.replace('0.3', 'nan')):
            with self.assertRaises(ValueError):
                matched.positions(bad)
