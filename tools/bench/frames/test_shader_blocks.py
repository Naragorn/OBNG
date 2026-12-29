import unittest

import shader_blocks as trial


class BlockTest(unittest.TestCase):
    def setUp(self):
        self.marks = {'forest': 200, 'finish': 9800}
        self.lines = [f'FoliageCycle: {i} {trial.ORDER[i%16]} {200*i} {200*i+200} grass 200 leaf 400 refused 0 errors 0'
                      for i in range(44)]

    def read(self, lines):
        return list(trial.blocks('\n'.join(lines), 400, self.marks))

    def test_two_balanced_cycles(self):
        steps = self.read(self.lines)
        self.assertEqual(len(steps), 32)
        self.assertEqual(steps[0], (2, 1650, 1790))
        self.assertEqual(steps[-1], (3, 7850, 7990))
        for i in range(0, 32, 4):
            self.assertEqual(sorted(row[0] for row in steps[i:i+4]), list(range(4)))
        for j in range(4):
            self.assertEqual(sorted(row[0] for row in steps[j:16:4]), list(range(4)))

    def test_invalid_or_partial(self):
        for short in ([], self.lines[:39], self.lines[:10]+self.lines[11:]):
            with self.assertRaises(ValueError):
                self.read(short)
        for before, after in [('grass 200', 'grass 0'), ('leaf 400', 'leaf 0'), ('refused 0', 'refused 1'),
                              ('errors 0', 'errors 1'), ('errors 0', 'truncated'), ('8 2 1600', '8 0 1600'),
                              ('1600 1800', '1600 1900'), ('1600 1800', '1600 1799')]:
            lines = list(self.lines)
            lines[8] = lines[8].replace(before, after)
            with self.subTest(before=before, after=after), self.assertRaises(ValueError):
                self.read(lines)
        self.marks['finish'] = 7999
        with self.assertRaises(ValueError):
            self.read(self.lines)

    def test_pair_within_group(self):
        groups = [{i: k+i for i in range(4)} for k in range(8)]
        self.assertEqual(trial.differences(groups, 3), [3]*8)
        del groups[1][1]
        with self.assertRaises(ValueError):
            trial.differences(groups, 3)
