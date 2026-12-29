import unittest

import grass_compact as gc
import test_grass_trim as trim


def fixture(proof=True, **changes):
    values = [5, 360, 4, 90, 1, 8, 0, 1, 1, 30, 240, 200, 80, 0, 3, 1, 600, 0, 42, 0]
    if not proof:
        values[6:] = [3] + [0] * 13
    row = dict(zip(gc.FIELDS, values, strict=True))
    row.update(changes)
    mode = 'compare' if proof else 'pack'
    return (trim.log(False) + '\nGrassCompact: ' + mode + ', repeated stock groups only\n' +
            'GrassCompact: ' + ' '.join(f'{k} {v}' for k, v in row.items()))


class GrassCompactTest(unittest.TestCase):
    def test_proof(self):
        self.assertEqual(gc.counts(fixture(), True)['after'], 200)
        for changes in (dict(before=200), dict(after=241), dict(alpha=0), dict(alpha=201),
                        dict(issued=0), dict(complete=0), dict(live=1), dict(checked=0), dict(mismatch=1),
                        dict(different=1), dict(errors=1), dict(native=0), dict(painted=0), dict(pixels=2)):
            with self.subTest(**changes), self.assertRaises(ValueError):
                gc.counts(fixture(**changes), True)

    def test_timing(self):
        self.assertEqual(gc.counts(fixture(False), False)['live'], 3)
        for changes in (dict(live=4), dict(live=2), dict(checked=1), dict(pixels=8), dict(draws=6),
                        dict(triangles=370), dict(writes=0), dict(removed=0), dict(errors=1)):
            with self.subTest(**changes), self.assertRaises(ValueError):
                gc.counts(fixture(False, **changes), False)

    def test_bad_evidence(self):
        for log in (fixture(False), fixture() + ' extra', fixture() + '\nGrassEarlyAlpha: discard',
                    fixture() + '\n' + fixture(writes=5).splitlines()[-1]):
            with self.subTest(log=log), self.assertRaises(ValueError):
                gc.counts(log, True)

    def test_only_one_route_change(self):
        base = b'[Route]\nGrassTrim=2\n'
        self.assertEqual(gc.preset(base, 2), gc.grass_trim.digest(b'[Route]\nGrassCompact=2\nGrassTrim=2\n'))
        for data in (b'[Route]\n', base + b'[Route]\n', base + b' grasscompact = 0\n',
                     base + b'GrassEarlyAlpha=1\n'):
            with self.assertRaises(ValueError):
                gc.preset(data, 2)

    def test_comparisons_cover_cache_hits(self):
        cache = '\nGrassCompactCache: lookups 7 hits 4 checked '
        self.assertEqual(gc.counts(fixture() + cache + '4', True)['checks'], 4)
        self.assertEqual(gc.counts(fixture(False) + cache + '0', False)['hits'], 4)
        for log in (cache + '0', cache + '3', cache + '4' + cache.replace('7', '6') + '4',
                    cache.replace('7', '9') + '4', cache.replace('7', '3') + '4', cache + 'bad'):
            with self.subTest(log=log), self.assertRaises(ValueError):
                gc.counts(fixture() + log, True)
        with self.assertRaises(ValueError):
            gc.counts(fixture(False) + cache + '4', False)
