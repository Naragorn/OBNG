import unittest

import cell_crossing as cc


def trace(i, centre):
    n = 9 if i == 4 else 5
    return (f'Scoped {round(centre*100)} 200 0 grid:Load=1/400/0/0/0 grid:LoadCell=25/50/0/0/0 '
            f'cell:Models={n}/280/{n}/280/60 cell:Buffered={n}/220/{n}/220/220 grid:Distant=1/50/0/0/0 '
            f'slot:4D63A0={n}/40/0/0/0')


class CellCrossingTest(unittest.TestCase):
    def test_scopes(self):
        log = '\n'.join(trace(i, c) for i, c in enumerate(cc.CENTRES))
        rows = cc.measured(log, 0, 100)
        self.assertEqual(len(rows), 7)
        self.assertEqual(rows[4][1]['cell:Models'], (9, 1.4))
        for bad in (log[1:], log + '\n' + log, log.replace(' 0 grid', ' 1 grid'),
                    log.replace('200 0', '0 0'), log.replace('=9/', '=5/'),
                    log.replace('/280/60', '/280/281'), log.replace(' 420 ', ' 470 '),
                    log.replace('cell:Buffered', 'cell:Models')):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                cc.measured(bad, 0, 100)

    def test_peak_crosses_window_boundary(self):
        times = [1, 4, 5, 6, 32, 34, 36, 55]
        values = [10, 5, 50, 20, 2, 33, 2]
        high = cc.peaks(times, values)
        self.assertEqual(high, [10, 20, 20, 20, 33, 2, 2])
        self.assertEqual(cc.summary(high + [1]*7)[-2:], ['17.000', '33.000'])
        for bad in (times[1:], [4, *times[1:]], [*times[:-1], 51], [5, *times[1:]]):
            with self.assertRaises(ValueError):
                cc.peaks(bad, values)

    def test_evidence(self):
        row = 'AttachWorld: cells 4 composed 8 collisions 1 fallback 2 other 3 mismatches 0'
        log = 'AttachWorld: mode 1\n' + row
        self.assertEqual(cc.evidence(log, 1), (4, 8, 1, 2, 3, 0))
        for bad in (row, log[:-1] + '1', log.replace('mode 1', 'mode 2'),
                    log.replace('composed 8', 'composed 0'), log.replace('other', 'missing'),
                    log + '\n' + row.replace('cells 4', 'cells 3')):
            with self.assertRaises(ValueError):
                cc.evidence(bad, 1)

    def test_preset(self):
        base = b'[Route]\nTerrainLayer=2\n'
        self.assertEqual(cc.preset(base), b'[Route]\nAttachWorld=2\nTerrainLayer=2\n')
        for bad in (cc.preset(base), base*2, b'[Shadow]\n', base + b'ATTACHWORLD=0'):
            with self.assertRaises(ValueError):
                cc.preset(bad)

    def test_handles(self):
        base = b'[Route]\n'
        self.assertEqual(cc.preset(base, arrays=True), base+b'PropertyArray=2\n')
        with self.assertRaises(ValueError):
            cc.preset(cc.preset(base), arrays=True)
        row = 'PropertyArray: init 1 empty 1 fallback 0 mismatches 0'
        log = 'PropertyArray: mode 2\n' + row
        self.assertEqual(cc.evidence(log, arrays=True), (1, 1, 0, 0))
        for bad in (log[:-1]+'1', log.replace('init 1', 'init 0'), log.replace('empty 1', 'empty 2'),
                    log+'\nAttachWorld: mode 2', log.replace('fallback 0', 'fallback 1')):
            with self.assertRaises(ValueError):
                cc.evidence(bad, arrays=True)
        proof = log.replace('mode 2', 'mode 1').replace('init 1', 'init 10')
        self.assertEqual(cc.evidence(proof, 1, arrays=True), (10, 1, 0, 0))
