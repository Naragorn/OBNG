import unittest

import pack_compare as compare


def quartet():
    return [
        f'PackAB {i} {i * 120} {i * 120 + 10} {(i + 1) * 120} {mode} {mode * 30}'
        for i, mode in enumerate((0, 1, 1, 0))
    ]


class CompareTests(unittest.TestCase):
    def test_require_complete_balanced_groups(self):
        rows = compare.parse(quartet() + ['PackAB 4 480 490 600 0 0'])
        self.assertEqual(len(rows), 1)
        self.assertEqual([x.mode for x in rows[0]], [0, 1, 1, 0])
        self.assertEqual(rows[0][1].warm, 130 / 1e7)

    def test_reject_broken_data(self):
        for line in (
            '1 120 130 240 0 0',
            '1 120 130 240 1 -3',
            '2 120 130 240 1 4',
            '1 121 130 240 1 3',
            '1 120 250 240 1 4',
        ):
            lines = quartet()
            lines[1] = 'PackAB ' + line
            with self.assertRaises(ValueError):
                compare.parse(lines)
        with self.assertRaises(ValueError):
            compare.parse(['PackAB 0 0 10 120 0 1'])
        with self.assertRaises(ValueError):
            compare.parse([])

    def test_exact_holds_entire_quartet(self):
        rows = compare.parse(quartet())
        stop = 480 / 1e7
        self.assertEqual(compare.match(rows, [(0, stop)], 0, stop), rows)
        self.assertEqual(compare.match(rows, [(0, stop / 2), (stop / 2, stop)], 0, stop), [])
        self.assertEqual(compare.match(rows, [(0, stop)], 0, stop * 0.99), [])
        self.assertEqual(compare.match(rows, [(0, stop)], 1e-8, stop), [])

    def test_sparse_frame_trace(self):
        rows = compare.parse(quartet())
        frames = [(i / 1e7, 0.001, 1) for i in range(0, 481, 10)]
        result = compare.measure(rows, frames, 1)
        self.assertEqual(result['frames'], 22)
        self.assertEqual(result['hits'], 2.5)
        with self.assertRaises(ValueError):
            compare.measure(rows, frames[::4], 1)
