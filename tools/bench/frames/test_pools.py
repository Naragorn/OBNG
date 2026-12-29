import unittest

import pools

INIT = 'PoolOrder: mode 1 at 0x00402697, workspace 296960 bytes, event timing on'
SORT = ('PoolOrder: mode 1 sorts 4 blocks 1000 indexed 3 / 960 mismatches 0 '
        'fallback small 1 shape 0 chain 0 capacity 0 busy 0 total 0.500 ms '
        'longest 0.250 ms at 100 for 102 blocks size 32')
PEAK = 'PoolOrder: longest release 2.150 ms at 50 committed bytes 16384 to 4096'
WINDOW = 'Route: pool page release (skip) - the release skipped 1, run 3 (2.650 ms, longest 2.150 ms)'


class PoolTest(unittest.TestCase):
    def test_complete(self):
        mode, s, peaks = pools.totals([INIT] + [SORT, PEAK, WINDOW] * 2)
        self.assertEqual(mode, 1)
        self.assertEqual((s['runs'], s['sorts'], s['used'], s['indexed']), (6, 8, 6, 1920))
        self.assertEqual((s['release_ms'], s['sort_ms'], s['sort_max']), (5.3, 1., .25))
        self.assertEqual(peaks[-1], pools.Peak(2.15, 50, 16384, 4096))
        for mode in ('0', '2'):
            s = SORT.replace('mode 1', 'mode ' + mode)
            if mode == '0':
                s = s.replace('3 / 960', '0 / 0').replace('small 1', 'small 0')
            self.assertEqual(pools.totals([INIT.replace('mode 1', 'mode ' + mode), s, PEAK, WINDOW])[0], int(mode))

    def test_refusal(self):
        for bad in [[], [INIT, PEAK, WINDOW], [INIT, SORT, PEAK], [INIT, SORT, WINDOW],
                    [INIT, SORT, PEAK, PEAK, WINDOW], [INIT, SORT, PEAK, WINDOW.replace('2.150', '1.000')]]:
            with self.assertRaises(ValueError):
                pools.totals(bad)
        for word in ('mismatches', 'busy', 'shape', 'capacity', 'chain'):
            with self.assertRaises(ValueError):
                pools.totals([INIT, SORT.replace(word + ' 0', word + ' 1'), PEAK, WINDOW])
