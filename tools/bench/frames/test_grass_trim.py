import unittest

import grass_trim as gt


def log(proof=True, **changes):
    values = [10, 9, 8, 8, 6, 3, 500, 140, 6, 5, 120, 0, 400, 0]
    if not proof:
        values[8:] = [0] * 6
    row = dict(zip(gt.KEYS, values, strict=True))
    row.update(changes)
    mode = 'compare' if proof else 'trim'
    return ('GrassTrim: ' + mode + ', stock GRASS2030/2004 only\n'
            'GrassTrim: ' + ' '.join(f'{key} {n}' for key, n in row.items()))


class GrassTrimTest(unittest.TestCase):
    def test_completed_only(self):
        self.assertEqual(gt.counts(log(), True)['tested'], 120)
        self.assertEqual(gt.counts(log(False), False)['saved'], 140)
        for changes in (dict(queries=5), dict(samples=1), dict(errors=1), dict(raw=0),
                        dict(complete=6), dict(tested=150), dict(draws=2)):
            with self.subTest(**changes), self.assertRaises(ValueError):
                gt.counts(log(**changes), True)

    def test_wrong_mode_or_corrupt_counter(self):
        for text in (log(False), log() + ' extra', log() + '\n' + log(draws=9).splitlines()[1]):
            with self.assertRaises(ValueError):
                gt.counts(text, True)
        with self.assertRaises(ValueError):
            gt.counts(log(False, queries=1), False)

    def test_only_one_route_edit(self):
        self.assertEqual(gt.preset(b'[Route]\nA=2\n', 1), gt.digest(b'[Route]\nGrassTrim=1\nA=2\n'))
        for data in (b'[Other]\n', b'[Route]\n[Route]\n', b'[Route]\ngrassTRIM=0\n'):
            with self.assertRaises(ValueError):
                gt.preset(data, 2)
