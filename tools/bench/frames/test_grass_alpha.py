import unittest

import grass_alpha as ga
import test_grass_trim as trim


def fixture(proof=True, **changes):
    values = [5, 0, 2, 0, 4, 1, 200, 0, 8] if proof else [5, 5, 2, 0, 0, 0, 0, 0, 0]
    row = dict(zip(ga.FIELDS, values, strict=True))
    row.update(changes)
    mode = 'compare' if proof else 'discard'
    return (trim.log(False) + '\nGrassEarlyAlpha: ' + mode + ', stock GRASS2004 only\n' +
            'GrassEarlyAlpha: ' + ' '.join(f'{k} {v}' for k, v in row.items()) +
            ('\nDrawReject: checked 15, mismatches 0, repeated 10' if proof else ''))


class GrassAlphaTest(unittest.TestCase):
    def test_compare(self):
        self.assertEqual(ga.evidence(fixture(), True)['repeated'], 10)
        for changes in (dict(native=0), dict(nonuniform=0), dict(different=1), dict(pixels=2),
                        dict(errors=1), dict(drawn=1), dict(eligible=6), dict(shaders=0)):
            with self.subTest(**changes), self.assertRaises(ValueError):
                ga.evidence(fixture(**changes), True)

    def test_timing(self):
        self.assertEqual(ga.evidence(fixture(False), False)['drawn'], 5)
        for changes in (dict(pairs=1), dict(errors=1), dict(drawn=4), dict(pixels=100)):
            with self.subTest(**changes), self.assertRaises(ValueError):
                ga.evidence(fixture(False, **changes), False)

    def test_counters(self):
        for log in (fixture().replace('mismatches 0', 'mismatches 1'),
                    fixture().replace('repeated 10', 'repeated 16'),
                    fixture().rsplit('\n', 1)[0], fixture() + ' extra',
                    fixture() + '\n' + fixture(pixels=100).splitlines()[-2]):
            with self.subTest(log=log), self.assertRaises(ValueError):
                ga.evidence(log, True)

    def test_preset(self):
        base = b'[Route]\nGrassTrim=2\n'
        self.assertNotEqual(ga.preset(base, 1), ga.preset(base, 2))
        for data in (b'[Route]\n', base + b'DrawReject = 0\n', base + b' grassearlyalpha=2\n'):
            with self.assertRaises(ValueError):
                ga.preset(data, 2)

    def test_draw_only(self):
        base = b'[Route]\nGrassTrim=2\n'
        self.assertEqual(ga.preset(base, 1, draw_only=True), ga.preset(base, 1))
        self.assertEqual(ga.preset(base, 2, draw_only=True),
                         ga.grass_trim.digest(b'[Route]\nDrawReject=2\nGrassTrim=2\n'))
        self.assertEqual(ga.evidence(fixture(), True, draw_only=True)['checked'], 15)
        self.assertEqual(ga.evidence(trim.log(False), False, draw_only=True)['saved'], 140)
        for log in (fixture(False), trim.log(False) + '\nDrawReject: checked 1, mismatches 0, repeated 1'):
            with self.subTest(log=log), self.assertRaises(ValueError):
                ga.evidence(log, False, draw_only=True)
