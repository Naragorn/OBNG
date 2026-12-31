"""Vulkan counter samples must pair by draw, not by CSV order."""
import io
import unittest

from fragment_report import collect, records, summarize, ROW


def sample(mode, count, serial=9, state=55, prims=10):
    return 17, prims, count, 405, state, serial, mode


class Fragments(unittest.TestCase):
    def test_sums_and_zero_coverage(self):
        rows = [sample(1, 200), sample(0, 100), sample(2, 0), sample(0, 50, 0, 63)]
        rows += [sample(mode, 0, 8) for mode in range(3)]
        data = collect(rows, {17})
        self.assertEqual(summarize(data, {17}, 405), [405, 1, 3, 30, 150, 50, 150, 2, 1, 100, 200, 0, 50])
        with self.assertRaises(ValueError):
            summarize(data, {17, 18}, 405)

    def test_broken_control(self):
        for bad in [[], [sample(1, 4)], [sample(2, 0, state=63)], [sample(2, 0, prims=3)],
                    [sample(2, 0, serial=8)], [sample(2, 0, serial=0)], [sample(3, 1)]]:
            with self.assertRaises(ValueError):
                collect([sample(0, 3), sample(1, 4)] + bad, {17})
        for state in (0, 183):
            with self.assertRaises(ValueError):
                collect([sample(i, 1, state=state) for i in range(3)], {17})

    def test_trace(self):
        blob = ROW.pack(1, 0, 0, 0, 0, 0, 0)+ROW.pack(*sample(0, 12))
        self.assertEqual(list(records(io.BytesIO(blob))), [sample(0, 12)])
        for short in (b'', blob[:-1], ROW.pack(0, 0, 0, 0, 0, 0, 0)):
            with self.assertRaises(ValueError):
                list(records(io.BytesIO(short)))
