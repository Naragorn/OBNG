import unittest

import combat_cost as cost


class CombatCostTest(unittest.TestCase):
    def test_exact_ranges_and_gaps(self):
        names = cost.Symbols([(10, 4, 'first'), (20, 3, 'second')])
        self.assertIsNone(names.find(8))
        self.assertEqual(names.find(13), 'first')
        self.assertIsNone(names.find(14))
        self.assertEqual(names.find(20), 'second')
        self.assertIsNone(names.find(23))

    def test_relocation_uses_executable_mapping_and_build_id(self):
        row = '1/1 8: PERF_RECORD_MMAP2 1/1: [0x8000(0x7000) @ 0x3000 <abcd>]: r-xp /bin/Oblivion'
        self.assertEqual(cost.load_bias([row], 'abcd', 0x4000), 0x4000)
        with self.assertRaises(ValueError):
            cost.load_bias([row], 'dcba', 0x4000)

    def test_keep_unknown_and_weight_only_main_thread(self):
        rows = [
            '11/11 5.3: 20 80 f1 (game)',
            '11/13 5.4: 80 80 f1 (game)',
            '11/11 6.1: 40 77 [unknown] (game)',
            '11/11 15.0: 80 80 f1 (game)',
        ]
        samples, periods = cost.profile(rows, {10: 0}, cost.Symbols([(0x80, 2, 'lookup')]), 0)[10]
        self.assertEqual((samples, periods['lookup'], periods['[unknown]']), (2, 20, 40))

    def test_rank_by_added_cycles_per_frame(self):
        base = {'flat': 20, 'rising': 10}
        busy = {'flat': 10, 'rising': 12, 'new': 5}
        self.assertEqual(cost.growth(base, 4, busy, 2), [('rising', 3.5), ('new', 2.5), ('flat', 0)])

    def test_native_miss_does_not_depend_on_the_last_installed_symbol_file(self):
        lines = ['11/11 5.3: 20 80 misleading (/some/bin/Oblivion)', '11/11 5.5: 10 70 external (libc.so)']
        _, events = cost.profile(lines, {10: 0}, cost.Symbols([]), 16)[10]
        self.assertEqual(events, {'[unknown]': 20, 'external': 10})
