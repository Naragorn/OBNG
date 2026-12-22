import unittest

import vr_ab


class BeatsTest(unittest.TestCase):
    def test_counts_beats_at_the_end_of_the_wait(self):
        t = 1 / 90
        # On time, then one that runs into the next beat and waits for it, then on time with hardly any wait.
        waits = [(0.0, t), (1.5 * t, 2 * t), (3.2 * t, 4 * t), (4.99 * t, 5 * t)]
        rows = vr_ab.beats(waits)
        self.assertEqual([r[3] for r in rows], [0, 1, 0])
        self.assertAlmostEqual(rows[1][2], 1.2 * t * 1000)
        result = vr_ab.summary(rows)
        self.assertAlmostEqual(result['fps'], 90 * 3 / 4)
        self.assertAlmostEqual(result['late'], 100 / 3)


if __name__ == '__main__':
    unittest.main()
