import unittest

import terrain_ride as tr


def evidence(proof=True, **kwargs):
    values = [10, 9, 8, 1, 2000, 3, 0, 4, 1, 300, 2048, 0, 0]
    if not proof:
        values[7:] = [0]*6
    row = dict(zip(tr.KEYS, values, strict=True))
    row.update(kwargs)
    return (f'TerrainLayer: mode {1 if proof else 2}\nTerrainLayer: ' +
            ' '.join(f'{key} {n}' for key, n in row.items()))


def mark(name, tick, coords):
    return (f'HandScript: mark {name} (tick {tick})\n'
            f'RoomFollow: at the mark - following, the feet at {coords},\n'
            'Free aim: at the mark - off; the view turned 102.0 tilted 0.0,\n')


class TerrainRideTest(unittest.TestCase):
    def test_proof(self):
        self.assertEqual(tr.counts(evidence(), True)['pairs'], 4)
        self.assertEqual(tr.counts(evidence(False))['empty'], 1)
        for changes in (dict(errors=1), dict(different=1), dict(painted=0), dict(native=0), dict(pairs=0),
                        dict(blocks=0), dict(changed=10), dict(empty=9), dict(saved=518), dict(saved=4090)):
            with self.subTest(**changes), self.assertRaises(ValueError):
                tr.counts(evidence(**changes), True)

    def test_refusals(self):
        for bad in (evidence(), evidence(False, pairs=1), evidence(False, pixels=2),
                    evidence(False) + '\n' + evidence(False, saved=1500).splitlines()[1],
                    evidence(False).replace('saved', 'missing')):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                tr.counts(bad)

    def test_course(self):
        log = mark('ride', 1, '-135042 -12592 11114') + mark('finish', 600000001, '-166600 -19300 11114')
        self.assertEqual(tr.course(log)[0], -166600)
        for a, b in [('600000001', '590000000'), ('-19300', '-19340'), ('102.0', '101.9'),
                     ('-166600', '-166900'), ('-135042', '-135043'), ('-19300 11114', '-19300 11115')]:
            with self.subTest(b=b), self.assertRaises(ValueError):
                tr.course(log.replace(a, b))

    def test_config(self):
        base = b'[Route]\nDrawReject=2\n'
        self.assertEqual(tr.preset(base), b'[Route]\nTerrainLayer=2\nDrawReject=2\n')
        for bad in (tr.preset(base), base*2, b'[Shadow]\n'):
            with self.assertRaises(ValueError):
                tr.preset(bad)

    def test_extremes(self):
        self.assertEqual(tr.metrics([1]*99+[101]), [100, '2.000', '1.000', '1.000', '101.000'])
        for bad in (float('nan'), 0, -1):
            with self.assertRaises(ValueError):
                tr.metrics([1, bad])
