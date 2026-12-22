import unittest

import beside

LINES = [
    '10.0 1:idle:10',
    '10.1 1:gamescope-wl:90 2:python3:50 3:ld.lld:30',
    '10.2 3:ld.lld:30 4:magick:20 5:a:b:10',
    '10.3 6:Main:200',
]


class BesideTest(unittest.TestCase):
    def test_sums_foreign_processes_only(self):
        ((start, end, cores),) = beside.bursts(LINES)
        self.assertEqual((start, end), (10.1, 10.2))
        self.assertAlmostEqual(cores['ld.lld'], 0.3)
        self.assertAlmostEqual(cores['a:b'], 0.1)

    def test_covers_the_refill_after_a_burst(self):
        found = beside.bursts(LINES)
        self.assertFalse(beside.disturbed(found, 10.05, 10.1))
        self.assertTrue(beside.disturbed(found, 10.05, 10.12))
        self.assertTrue(beside.disturbed(found, 10.34, 10.36))
        self.assertFalse(beside.disturbed(found, 10.36, 10.38))

    def test_rejects_a_clock_that_stands_still(self):
        with self.assertRaises(ValueError):
            beside.bursts(['1.0 ', '1.0 '])


if __name__ == '__main__':
    unittest.main()
