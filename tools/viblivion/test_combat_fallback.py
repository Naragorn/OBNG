import unittest

import combat_fallback as f
import combat_scoped as scoped


class ReasonsTest(unittest.TestCase):
    def test_only_one_join_total_per_source_and_step(self):
        prefix = ['CombatJoinSources targets=1', 'CombatEvents installed join=1 active=1']
        row = 'EventAdd 12 playerMember 21 50000 4900 FF000020'
        self.assertEqual(f.join_rows(prefix + [row], 20)[12]['playerMember'], (21, 5.0, 0.49, 'FF000020'))
        tagged = [row.replace('playerMember 21', arm) for arm in ['guardA 2', 'guardB 1', 'guardOriginal 1']]
        trial = prefix + ['CombatGuardTrial ABBA']
        data = f.join_rows(trial + tagged, 20)
        self.assertEqual(f.guard_costs(data[12]), [(2, 5, 0.49), (2, 10, 0.49)])
        for bad in [prefix + tagged, trial + tagged[1:], trial + tagged + [row.replace('playerMember', 'guard')]]:
            with self.assertRaises(ValueError):
                f.join_rows(bad, 20)
        for bad in [
            [row],
            prefix + [row, row],
            prefix + [row.replace('4900', '51000')],
            prefix + [row.replace('12 ', '20 ')],
            prefix + [row.replace('playerMember', 'missing')],
        ]:
            with self.assertRaises(ValueError):
                f.join_rows(bad, 20)

    def test_expanded_comparison_is_counted_only_on_accepted_events(self):
        shadow = 'EventLookup 6 0 1000 1 1 2 1 1 0 0'
        extra = 'EventExtended 0 1 2'
        steps, _ = f.parse([shadow])
        self.assertEqual(f.extensions([shadow, extra], steps), {0: (1, 2)})
        for bad in [[extra, extra], [extra + '0'], ['EventExtended 1 0 1']]:
            with self.assertRaises(ValueError):
                f.extensions(bad, steps)
        with self.assertRaises(ValueError):
            f.parse([shadow.replace('1 1 0 0', '1 1 1 0')])
        for mode, pattern in [(7, '0110'), (8, '1001')]:
            rows = [f'EventLookup {mode} {i} {i * 100} {arm} 1 2 1 1 0 300' for i, arm in enumerate(pattern)]
            steps, _ = f.parse(rows)
            with self.assertRaises(ValueError):
                f.extensions([f'EventExtended {pattern.index("0")} 1 0'], steps)

    def test_exact_coverage(self):
        rows = ['EventLookup 5 0 1000 1 1 1 1 0 0 300', 'EventLookup 5 1 2000 1 3 6 1 2 0 2750']
        reject = 'EventReject 1 flee 3 1 FF000020 2'
        steps, reasons = f.parse(rows + [reject])
        self.assertEqual(steps[1].us, 1000)
        self.assertEqual(reasons[1]['flee'], (3, 1, 'FF000020', 2))
        for bad in [
            [],
            [reject, reject],
            [reject.replace('1 flee', '0 flee')],
            [reject.replace('3 1', '3 4')],
            [reject.replace('020 2', '020 4')],
            [reject.replace('flee', 'unknown')],
        ]:
            with self.assertRaises(ValueError):
                f.parse(rows + bad)
        with self.assertRaises(ValueError):
            f.parse([rows[1], reject])

    def test_no_shortcut_needed_to_observe_fallback(self):
        with self.assertRaises(ValueError):
            f.parse(['EventLookup 6 0 110 1 1 1 0 0 0 0', 'EventReject 0 bypass 1 0 00000000 1'])
        steps, _ = f.parse(['EventLookup 5 0 110 1 1 1 0 0 0 99', 'EventReject 0 bypass 1 0 00000000 1'])
        self.assertEqual(steps[0].events, 1)

    def test_align_phase_end_to_one_step_only(self):
        rows = [f'EventLookup 5 {i} {i * 1000} 1 1 1 1 0 0 70' for i in range(3)]
        steps, _ = f.parse(rows)
        parts = [(986, {'ai': 0.9}), (1906, {'ai': 0.8})]
        self.assertEqual(f.align(steps[1:], parts), {1: {'ai': 0.9}, 2: {'ai': 0.8}})
        for bad in [parts[:1], [(1002, {'ai': 0.8}), parts[1]], parts + [(2000, {'ai': 0.1})]]:
            with self.assertRaises(ValueError):
                f.align(steps[1:], bad)

    def test_whole_step_scope_is_exclusive(self):
        row = 'Scoped 10100 100 0 step=1/1000/1/1000/300 high=1/700/1/700/200 detect=2/500/2/500/500'
        steps = scoped.parse([row], scope='step')
        self.assertEqual(steps[0].stats['high'].own, 2)
        for bad in [row.replace('/200', '/201'), row.replace('1/700/1/700/200', '2/701/1/700/200')]:
            with self.assertRaises(ValueError):
                scoped.parse([bad], scope='step')

    def test_longest_script_is_inclusive_and_tied_to_one_scope(self):
        frame = 'Scoped 10100 100 0 step=1/1000/1/1000/300 runner=2/700/2/700/700'
        tag = 'TimedScript 10100 runner 247514DF 00000014 550'
        self.assertEqual(f.script_peaks([frame, tag]), {1010: {'runner': ('247514DF', '00000014', 5.5)}})
        for bad in [
            tag + '0',
            tag.replace('10100', '10101'),
            tag.replace('runner', 'cmdAlarm'),
            tag.replace('247514DF', 'unknown'),
            tag.replace('550', '99'),
        ]:
            with self.assertRaises(ValueError):
                f.script_peaks([frame, bad])
        with self.assertRaises(ValueError):
            f.script_peaks([frame, tag, tag])

    def test_compare_only_complete_groups_and_keep_reasons_by_arm(self):
        lines = []
        for i, arm in enumerate('011001100110'):
            lines.append(f'EventLookup 7 {i} {i * 100} {arm} 2 3 2 {arm} 0 300')
            if arm == '0':
                lines.append(f'EventReject {i} flee 1 0 0001DA8D 1')
        steps, reasons = f.parse(lines)
        self.assertEqual(f.arm_rejections(steps, reasons, 300, 1030), [(6, {'flee': 2}), (6, {})])

    def test_find_sustained_control_flight_bursts_without_selecting_by_cost(self):
        steps = []
        reasons = {}
        for i, rejected in enumerate([99, 90, 91, 94, 0, 100, 100, 99]):
            for arm in (0, 1):
                serial = 2 * i + arm
                steps.append(f.lookup.Step(7, serial, i * 1000000 + 1 + arm, arm, 1, 100, 0, 0, 0, 0, 1))
                reasons[serial] = {'flee': (100 if arm else rejected, 0, '0001DA8D', 1)}
        self.assertEqual(f.flight_bursts(steps, reasons, 0), [(2, 4), (5, 7)])
