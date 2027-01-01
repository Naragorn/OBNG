import unittest

from fragment_concentration import concentration, summarize


class Concentration(unittest.TestCase):
    def test_order(self):
        self.assertEqual(concentration([1, 7, 3, 5], 2), 12)
        self.assertEqual(concentration([0, 0], 10), 0)
        for row, count in (([],1), ([-1,2],1), ([1],0)):
            with self.assertRaises(ValueError):
                concentration(row, count)

    def test_rank_per_frame_and_blend(self):
        rows = [(1, 1, 3, 405, 8, 0, 0)] * 12 + [(2, 1, 4, 405, 8, 0, 0)]
        rows += [(1, 1, 0, 405, 0, 0, 0), (1, 1, 1, 14, 0, 0, 0), (2, 1, 0, 14, 0, 0, 0)]
        rows += [(2,1,n,14,1,1,i) for i,n in enumerate([2_000_000,8_000_000,0])]
        summary = {tuple(row[:2]):row for row in summarize(rows,{1,2})}
        self.assertEqual(summary[405,1][-2:], ['85.000','0.000'])
        self.assertEqual(summary[405,0][-2:], ['',''])
        self.assertEqual(summary[14,0][-3:], [2_000_000,'100.000','100.000'])
        for bad in (rows[:-1], rows[13:]):
            with self.assertRaises(ValueError):
                list(summarize(bad,{1,2}))
