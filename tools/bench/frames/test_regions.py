import io
import unittest

import regions
import segments

GOOD = 'Probe: heap range 00001000..00006000 top 8200 peak 9000 blocks 70 free 2 tick 81000000'
TABLE = ','.join(segments.HEADER) + '\n' + ''.join(
    f'market,80010000,80020000,45,{a:X},{b:X},rw-p,anon,20,{size},0\n'
    for a, b, size in [(0, 0x1000, 4), (0x1000, 0x2000, 1),
                       (0x2000, 0x3000, 3), (0x3000, 0x7000, 7), (0x7000, 0x8200, 2)])


class RegionsTest(unittest.TestCase):
    def split(self, data=TABLE, line=GOOD, marks=None, rate=regions.RATE):
        return regions.split(io.StringIO(data), regions.snapshots([line]),
                             {'market': 10000} if marks is None else marks, rate)

    def test_counts(self):
        v = self.split()['market']
        self.assertEqual((v.tick, v.mapped), (80015000, 0x5000))
        self.assertEqual((v.inside, v.outside, v.crossing), (4, 6, 7))
        self.assertEqual(v.heap.blocks, 70)
        v.add(0, v.heap.start + 1, 21)
        self.assertEqual(v.crossing, 28)

    def test_clock_and_marks(self):
        for bad in [dict(rate=0), dict(marks={}), dict(marks={'market': 12000}),
                    dict(marks={'market': 1, 'woods1': 210000000}),
                    dict(data=TABLE.replace('45,1000', '46,1000')),
                    dict(line=GOOD.replace('81000000', '45000000'))]:
            with self.assertRaises(ValueError):
                self.split(**bad)

    def test_summaries(self):
        nxt = GOOD.replace('81000000', '82000000')
        self.assertEqual(len(regions.snapshots([GOOD, 'Probe: game heap', nxt])), 2)
        for bad in [[], [GOOD, GOOD], [GOOD, nxt.replace('6000', '7000')],
                    [GOOD, nxt[:-13]], [GOOD.replace('8200', '25000')]]:
            with self.assertRaises(ValueError):
                regions.snapshots(bad)
