import io
import unittest

import roots

FIRST = 'begin 30 0 0 0\n1 00000014 10 0 0 0\nend\n'
LAST = 'begin 60 0 0 0\n1 00000014 10 40 1 50\n2 00000014 0 48 0 49\nend\n'


class LifeTest(unittest.TestCase):
    def test_scans(self):
        stop, rows = roots.parse(io.StringIO(FIRST + LAST))
        self.assertEqual((stop, len(rows)), (60, 2))
        self.assertEqual([roots.state(rows[1], i) for i in [9, 10, 40, 50]],
                         ['unknown', 'loaded', 'held', 'freed'])
        self.assertEqual([roots.state(rows[2], i) for i in [47, 48, 49]], ['unknown', 'zero', 'freed'])
        self.assertEqual(roots.state(roots.Root(1, 0, 10, -1, 0), 11), 'negative')

    def test_release_times_only_for_observed_pairs(self):
        _, rows = roots.parse(io.StringIO(FIRST + LAST))
        rows.update({3: roots.Root(4, 1, 4, 2, 0), 4: roots.Root(3, 5, 0, 0, 8),
                     5: roots.Root(2, 1, 5, 1, 4), 6: roots.Root(4, 4, 6, -1, 20),
                     7: roots.Root(1, 2, 4, 0, 4)})
        self.assertEqual(roots.release_delays(rows, 10_000_000), {'zero': [0.1, 0], 'positive': [1]})
        with self.assertRaises(ValueError):
            roots.release_delays(rows, 0)

    def test_refusals(self):
        for bad in ('', FIRST * 2, FIRST[:-3], FIRST.replace('30 0', '30 1'), FIRST.replace('0 0 0\n1', '0 1 0\n1'),
                    FIRST.replace('0 0 0\n1', '0 0 1\n1'),
                    FIRST + LAST.replace('10 40', '11 40'), LAST.replace('2 00', '1 00'),
                    LAST + LAST.replace('60 ', '70 ').replace('1 50', '1 0'),
                    LAST + 'begin 80 0 0 0\nend\n', LAST.replace('10 40', '55 40')):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                roots.parse(io.StringIO(bad))

    def test_visit_and_coverage(self):
        from contextlib import redirect_stdout
        end, rows = roots.parse(io.StringIO(FIRST + LAST))
        output = io.StringIO()
        with redirect_stdout(output):
            roots.report((end, rows), {'market': 1, 'woods1': 33, 'repeat1': 45, 'done': 62}, 1, 0x14)
        lines = output.getvalue().splitlines()
        self.assertIn('market 1 0 0 0 0', lines)
        self.assertIn('woods1 0 0 1 0 0', lines)
        self.assertIn('repeat1 0 2 0 0 0', lines)
        for marks, actor in (({}, None), ({'done': 65}, None), ({'done': 60}, 0x15),
                             ({'repeat1': 55, 'done': 60}, None)):
            with self.subTest(marks=marks, actor=actor), redirect_stdout(io.StringIO()), self.assertRaises(ValueError):
                roots.report((end, rows), marks, 1, actor)
