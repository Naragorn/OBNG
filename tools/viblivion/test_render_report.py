import unittest

import render_report as report


def pair(start, end):
    return [
        f'RenderCost {start} {end} 160000000 0 0 8 0 64000000/8' + ' 0/0' * 9,
        f'RenderCost {start} {end} 160000000 0 1 8 456 8000000/8 24000000/16 16000000/30 24000000/16' + ' 0/0' * 6,
    ]


class ReportTest(unittest.TestCase):
    def test_self_times_and_reference_use_separate_denominators(self):
        rows = report.blocks(['other', *pair(0, 80000000), *pair(80000000, 160000000)])
        budget = report.collect(rows, 0, 0.16)
        self.assertEqual(budget['frames'], 32)
        self.assertEqual(budget['reference'], 4.0)
        self.assertEqual(budget['scene_ms'], 4.5)
        self.assertEqual(budget['walk'], 1.0)
        self.assertEqual(budget['finish_n'], 2)
        self.assertEqual(budget['visits'], 57)
        self.assertEqual(report.collect(rows, 0.01, 0.16)['frames'], 16)

    def test_faulted_clocks_missing_rows_and_overlaps_are_not_evidence(self):
        a, b = pair(0, 80000000)
        for lines in [
            [a],
            [b, a],
            [a, b, a, b],
            [a, b, *pair(81000000, 161000000)],
            [a, b.replace('0 1 8', '1 1 8')],
            [a, b.split(' 456')[0]],
            [a, b.replace(' 1 8 ', ' 1 0 ')],
            [a, b.replace('8000000/8', '180000000/8')],
            [a.replace('0/0', '1/0'), b],
        ]:
            with self.assertRaises(ValueError):
                report.blocks(lines)

    def test_select_whole_contiguous_groups_at_target(self):
        rows = report.blocks([*pair(0, 80000000), *pair(80000000, 160000000), *pair(160000000, 240000000)])
        self.assertEqual(report.longest(rows, [(0.0, 0.12), (0.14, 0.24)], 0, 0.24), (0, 0.08))
        self.assertEqual(report.longest(rows, [(0.02, 0.24)], 0, 0.24), (0.08, 0.24))
        self.assertIsNone(report.longest(rows, [(0.02, 0.1)], 0, 0.24))
        self.assertIsNone(report.longest(rows, [(0, 1)], 0.01, 0.15))
        with self.assertRaises(ValueError):
            report.collect(rows, 0.01, 0.15)


class DriverTest(unittest.TestCase):
    def test_api_counts_and_times_are_main_thread_only(self):
        rows = report.blocks(pair(0, 80000000))
        line = 'RenderStates 0 0 40000/160/32' + ' 0/0/0' * 9
        info = report.api_cost(rows, [line], 0, 0.08)
        self.assertEqual(info['vs_const'], (0.5, 20, 4))
        for bad in [[], [line, line], [line.replace(' 0 0 ', ' 0 2 ')], [line.replace('/32', '/200')]]:
            with self.assertRaises(ValueError):
                report.api_cost(rows, bad, 0, 0.08)


class ShaderReportTest(unittest.TestCase):
    def test_shader_clocks_cannot_exceed_owning_primitive(self):
        a, b = pair(0, 80000000)
        b = b[:-4] + ' 16000000/40'
        rows = report.blocks([a, b])
        empty = 'RenderSlots 0 0' + ' 0/0' * 8
        timed = 'RenderSlots 0 1' + ' 0/0' * 4 + ' 12000000/40' + ' 0/0' * 3
        self.assertEqual(report.shader_cost(rows, [empty, timed], 0, 0.08)['skin_programs'], (0.75, 5.0))
        for bad in [[empty], [empty, empty], [empty, timed.replace('12000000', '17000000')]]:
            with self.assertRaises(ValueError):
                report.shader_cost(rows, bad, 0, 0.08)


class PackTest(unittest.TestCase):
    def test_returning_to_layout_separate_from_any_change(self):
        rows = report.blocks(pair(0, 80000000))
        line = 'RenderPacks 0 16000000/120 8000000/40 6000000/80 3000000/24'
        rates = report.pack_cost(rows, [line], 0, 0.08)
        self.assertEqual(rates['return'], (1.0, 15.0))
        self.assertEqual(rates['layout'], (0.5, 5.0))
        for bad in [[], [line, line], [line.replace('/120', '/0')]]:
            with self.assertRaises(ValueError):
                report.pack_cost(rows, bad, 0, 0.08)
