import unittest

from frames import Frame
from pairs import Window, compare, windows


def rows():
    return [Frame(i-2, i, 0, 0, 0) for i in range(10, 6200, 10)]


def periods():
    return [Window(i*1000, (i+1)*1000, 'on' if i%2 else 'off',
                   {'anim': (100, 50. if i%2 else 100.), 'refs': (2500, 10.)}) for i in range(1, 6)]


def paired(data, trace=None):
    return compare(data, trace if trace is not None else rows(), 1000, 'anim', 60)


class PairsTest(unittest.TestCase):
    def test_summary_describes_preceding_time(self):
        data = ['Ignored: on until tick 9', 'Warm: on until tick 1000',
                'Timed anim 0x00440400 - 6 calls, 3.000 ms in all ',
                'Warm: off until tick 2000', 'Timed anim 0x00440400 - 100 calls, 75.500 ms in all ']
        self.assertEqual(list(windows(data, 'Warm')), [Window(1000, 2000, 'off', {'anim': (100, 75.5)})])
        for bad in [data[-1], data[-2]]:
            with self.assertRaises(ValueError):
                list(windows(data+[bad], 'Warm'))

    def test_adjacent_pairs_both_orders(self):
        for start in range(2):
            pairs, pooled, excess = paired(periods()[start:])
            self.assertEqual(excess, 1-start)
            self.assertEqual(len(pairs), 2)
            self.assertEqual(pooled['on']['n'], 190)
            self.assertEqual(pooled['off']['n'], 190)
            self.assertEqual([(a['anim'], b['anim']) for a, b in pairs], [(1., .5)]*2)
            self.assertEqual(pairs[0][0]['refs'], .1)
            self.assertEqual(pairs[0][1]['frame.mean'], 10.)

    def test_broken_series(self):
        data = periods()
        for bad in (data[:3], data[::2], data[1:]+data[:1]):
            with self.assertRaises(ValueError):
                paired(bad)
        for kwargs in (dict(start=1990), dict(end=3400), dict(mode='on'),
                       dict(timers={}), dict(timers={'anim': (0, 0)}),
                       dict(timers={'anim': (100, 50)}), dict(timers={'anim': (40, 35)})):
            with self.assertRaises(ValueError):
                paired([data[0], data[1]._replace(**kwargs), *data[2:]])

    def test_menu_and_short_trace(self):
        data = rows()
        for short in [data[101:], data[:-30]]:
            with self.assertRaises(ValueError):
                paired(periods(), short)
        data[298] = data[298]._replace(menu=1)
        with self.assertRaises(ValueError):
            paired(periods(), data)
