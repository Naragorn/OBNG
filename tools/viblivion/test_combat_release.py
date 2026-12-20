import unittest

import combat_release as release


class ComparisonTest(unittest.TestCase):
    def test_require_the_gold_road_view_at_each_checkpoint(self):
        lines = [
            f"HandScript: mark {mark}{n} (t=0)\nCamera: standing eye at the mark - not held, the engine's eye 0.1 -205.81 170.0"
            for n in (10, 25, 50, 100, 150)
            for mark in ('wave', 'check')
        ]
        log = '\n'.join(lines)
        release.check_view(log)
        for bad in (
            log.replace('-205.81', '-2.2', 1),
            log.replace('check25 ', 'check50 '),
            '\n'.join(lines[:-1]),
            log.replace('not held', 'held', 1),
        ):
            with self.assertRaises(ValueError):
                release.check_view(bad)

    def test_long_frame_over_edge_is_counted_if_it_explains_the_gap(self):
        data = [(0.8, 100, 1), (1.0, 200, 1), (1.4, 400, 1), (2.213, 813, 1), (2.5, 287, 1)]
        result = release.covering_summary(data, 1, 2, 2.4)
        self.assertEqual(result[:2], (2, 606.5))
        self.assertEqual(result[4], 813)
        self.assertEqual(release.covering_summary(data, 0.9, 1.4, 2.4)[0], 2)
        for bad in (
            data[2:],
            data[:3],
            data[:2] + data[3:],
            data[:3] + [(2.213, 80, 1)],
            data[:3] + [(2.213, 813, 0)],
            data[:3] + [(2.213, float('nan'), 1)],
        ):
            with self.assertRaises(ValueError):
                release.covering_summary(bad, 1, 2, 2.4)
        with self.assertRaises(ValueError):
            release.covering_summary(data, 1, 2, 2.1)

    def test_exit_peak_uses_only_frames_ending_in_the_first_two_seconds(self):
        data = [(0.5, 100, 1), (0.9, 400, 1)] + [(i / 10, 100, 1) for i in range(10, 26)]
        data += [(3.0, 500, 1), (3.1, 100, 1)]
        self.assertEqual(release.exit_peak(data, 1.0), 100)
        for bad in (data[:15], data[5:], data[:10] + data[12:]):
            with self.assertRaises(ValueError):
                release.exit_peak(bad, 1.0)

    def test_population_includes_all_frames_and_worst(self):
        a = (2, 20, 21, 21, 21, 100)
        b = (4, 5, 6, 6, 6, 0)
        self.assertEqual(release.combine([a, b]), (6, 10, 100, 21))
        with self.assertRaises(ValueError):
            release.combine([])

    def test_confirm_every_route_and_reject_probes(self):
        enabled = '\n'.join(release.ROUTES)
        release.check_routes(enabled, True)
        release.check_routes('Base plugin', False)
        for marker in release.ROUTES:
            with self.assertRaises(ValueError):
                release.check_routes(enabled.replace(marker, ''), True)
        for log in (
            enabled.replace('CombatStop installed mode=1', 'CombatStop installed mode=3'),
            enabled + '\nStopStep 4',
            enabled + '\nCombatLookup refused',
        ):
            with self.assertRaises(ValueError):
                release.check_routes(log, True)
        with self.assertRaises(ValueError):
            release.check_routes(enabled, False)

    def test_matched_inputs_only(self):
        settings = ['x', 'x', 'x', 'x']
        release.check_order([False, True, True, False], settings)
        release.check_order([True, False], settings[:2])
        for flags, context in [
            ([True], ['x']),
            ([True, True], ['x', 'x']),
            ([False, True], ['x', 'y']),
            ([False, True, False, True], settings),
        ]:
            with self.assertRaises(ValueError):
                release.check_order(flags, context)
