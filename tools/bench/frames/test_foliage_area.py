import unittest

import foliage_area as area


def line(i, kind):
    return (f'FoliageArea: {100*i} {100*i+100} {kind} hits 640 chosen 10 refused 1 ready 9 bad 0 '
            'zero 1 1 1 1 primitives 64 29 area 100 70 60 40 31 24')


class AreaTest(unittest.TestCase):
    def setUp(self):
        self.rows = [line(i, k) for i in range(10) for k in (0, 1)]

    def read(self, rows):
        return area.windows('\n'.join(rows), 150, 865, 100)

    def test_keep_only_bracketed_pairs(self):
        seconds, (grass, leaf) = self.read(self.rows)
        self.assertEqual(seconds, 6)
        self.assertEqual(grass, leaf)
        self.assertEqual(grass['raw'], 600)
        self.assertEqual(area.zero(leaf), 24)
        self.assertEqual(leaf['ready'], 54)
        self.assertEqual(leaf['zero_area'], 144)
        self.assertEqual(area.rejection(leaf), (.36, .16))

    def test_partial_depth_lower_bound_never_negative(self):
        row = dict(raw=100, depth=92, both=60, zero_area=20)
        self.assertEqual(area.rejection(row), (.2, 0.))

    def test_lost_or_mixed_queries(self):
        for rows in ([], self.rows[:8], self.rows[:-1], self.rows[:6] + self.rows[8:],
                     self.rows + ['FoliageAreaError: late query'], self.rows + ['FoliageArea: incomplete']):
            with self.assertRaises(ValueError):
                self.read(rows)
        for before, after in [('bad 0', 'bad 1'), ('refused 1', 'refused 0'), ('ready 9', 'ready 10'),
                              ('zero 1', 'zero 9'), ('64 29', '64 65'), ('40 31', '40 41'),
                              ('100 70', '100 81'), ('31 24', '31 61'), ('300 0 hits', '300 1 hits')]:
            copy = self.rows.copy()
            copy[4] = copy[4].replace(before, after)
            with self.subTest(change=after), self.assertRaises(ValueError):
                self.read(copy)
