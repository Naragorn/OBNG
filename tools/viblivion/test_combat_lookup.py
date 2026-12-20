import unittest

import combat_lookup as lookup


class LookupTest(unittest.TestCase):
    def test_complete_groups_only(self):
        rows = [
            f'EventLookup 3 {i} {i * 1000} {x} 3 4 {x} {x * 2} 0 3000'
            for i, x in enumerate([0, 1, 1, 0, 0, 1, 1, 0, 0])
        ]
        steps = lookup.parse(rows)
        a, b = lookup.groups(steps, 0, 8000)
        self.assertEqual([x.serial for x in a], [4, 7])
        self.assertEqual([x.serial for x in b], [5, 6])
        for bad in [
            rows[1:],
            rows[:3] + rows[4:],
            [*rows, rows[-1]],
            rows[:1] + ['EventLookup 3 1 1010 1 3 4 0 1 1 3'],
            rows[:1] + ['EventLookup 3 1 1010 0 3 4 0 1 0 3'],
        ]:
            with self.assertRaises(ValueError):
                lookup.parse(bad)

    def test_shadow_refuses_no_coverage(self):
        with self.assertRaises(ValueError):
            lookup.parse(['EventLookup 2 0 1000 0 2 2 0 0 0 0'])
