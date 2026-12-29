import unittest

import shader_blocks as trial


class BlockTest(unittest.TestCase):
    def setUp(self):
        self.marks = {'forest': 0, 'finish': 8000}
        self.lines = [f'FoliageCycle: {i} {trial.ORDER[i%16]} {200*i} {200*i+200} grass 200 leaf 400 refused 0 errors 0'
                      for i in range(40)]

    def read(self, lines):
        return list(trial.blocks('\n'.join(lines), 100, self.marks))

    def test_two_balanced_cycles(self):
        steps = self.read(self.lines)
        self.assertEqual(len(steps), 32)
        self.assertEqual(steps[0], (1, 840, 990))
        self.assertEqual(steps[-1], (2, 7040, 7190))
        for i in range(0, 32, 4):
            self.assertEqual(sorted(row[0] for row in steps[i:i+4]), list(range(4)))
        for j in range(4):
            self.assertEqual(sorted(row[0] for row in steps[j:16:4]), list(range(4)))

    def test_invalid_or_partial(self):
        for short in ([], self.lines[:35], self.lines[:8]+self.lines[9:]):
            with self.assertRaises(ValueError):
                self.read(short)
        for before, after in [('grass 200', 'grass 0'), ('leaf 400', 'leaf 0'), ('refused 0', 'refused 1'),
                              ('errors 0', 'errors 1'), ('errors 0', 'truncated'), ('4 1 800', '4 0 800'),
                              ('800 1000', '800 1050'), ('800 1000', '800 999')]:
            lines = list(self.lines)
            lines[4] = lines[4].replace(before, after)
            with self.subTest(before=before, after=after), self.assertRaises(ValueError):
                self.read(lines)
        self.marks['finish'] = 7199
        with self.assertRaises(ValueError):
            self.read(self.lines)

    def test_pair_within_group(self):
        groups = [{i: k+i for i in range(4)} for k in range(8)]
        self.assertEqual(trial.differences(groups, 3), [3]*8)
        del groups[1][1]
        with self.assertRaises(ValueError):
            trial.differences(groups, 3)
