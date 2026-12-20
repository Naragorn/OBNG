import unittest
from pathlib import Path

import combat_probe as probe
import combat_scoped as scoped


class ScopeTest(unittest.TestCase):
    def test_require_complete_classic_probe(self):
        setup = [
            'Timed: 21 of 21 functions timed at entry and return, on the thread that first calls the first of them',
            'Timed: Scoped totals and exclusive ticks within detect',
        ]
        scoped.check_classic(setup, False)
        scoped.check_classic(['EventTrial installed'], True)
        for lines in (setup[:1], setup[1:], [setup[0].replace('21 of', '20 of'), setup[1]]):
            with self.assertRaises(ValueError):
                scoped.check_classic(lines, False)
        with self.assertRaises(ValueError):
            scoped.check_classic(['EventTrial incomplete, discard capture'], True)

    def test_checked_event_overlay(self):
        src = Path(__file__).resolve().parents[3] / 'viblivion/src'
        if not src.exists():
            self.skipTest('private fork is absent')
        for name, marker in [
            ('Oblivion/AI/MiddleHighProcess.cpp', 'ObngTrialJoin(pevent,'),
            ('Oblivion/AI/SpectatorPackage.cpp', 'ObngTrialActive(pevent)'),
            ('FpsUnlock.cpp', 'ObngTrialStep(s_aiMarks[0]'),
        ]:
            data = (src / name).read_bytes()
            with self.assertRaises(ValueError):
                probe.checked_source(data + b' ', name, trial=True)
            code = probe.checked_source(data, name, trial=True)
            self.assertEqual(code.count(marker), 1)
            self.assertNotIn('obscope::', code)
            self.assertNotIn(marker, probe.checked_source(data, name))

    def test_trial_needs_matching_joins_and_valid_visits(self):
        line = 'EventTrial 125 3 2 0 320 12 100 700 200 0'
        self.assertEqual(scoped.trial_rows([line])[0][1].duplicates, 3)
        for rows in [
            [],
            [line, line],
            [line[:-1] + '1'],
            [line[:-2]],
            [line.replace('320', '1')],
            [line.replace('700', '100')],
            [line.replace('200', '150')],
            [line.replace('100 700 200', '0 700 0')],
            [line.replace('3 2 0 320 12', '0 0 1 320 0')],
            [line.replace('3 2 0', '3 0 0')],
            [line, 'EventTrial incomplete'],
        ]:
            with self.assertRaises(ValueError):
                scoped.trial_rows(rows)

    def test_native_scope_overlay(self):
        src = Path(__file__).resolve().parents[3] / 'viblivion/src'
        if not src.exists():
            self.skipTest('private fork is absent')
        tags = []
        for name, points in probe.SCOPES.items():
            data = (src / name).read_bytes()
            with self.assertRaises(ValueError):
                probe.checked_source(data + b' ', name, scoped=True)
            code = probe.checked_source(data, name, scoped=True)
            self.assertEqual(code.count('obscope::Call '), len(points))
            self.assertNotIn('obcost::', code)
            self.assertNotIn('pNewLine->uiOffset + 1);', code)
            tags.extend(points.values())
        self.assertEqual(len(tags), len(set(tags)))
        self.assertEqual(tags[0], 'detect')
        self.assertEqual(len(tags), 20)
        fps = (src / 'FpsUnlock.cpp').read_bytes()
        self.assertEqual(probe.checked_source(fps, 'FpsUnlock.cpp', scoped=True).count('obscope::Step('), 1)

    def line(self, stamp=1000000):
        return (
            f'Scoped {stamp} 1000 0 step=1/100000/0/0/0 detect=2/22000/2/22000/12000 '
            'events=3/20000/1/10000/6000 active=1/4000/1/4000/4000'
        )

    def test_partition(self):
        sample = scoped.parse(['other', self.line()])[0]
        self.assertEqual(sample.end, 1000000)
        self.assertEqual(sample.stats['events'].ms, 20)
        self.assertEqual(sample.stats['events'].inside, 1)
        self.assertEqual(sample.stats['events'].own, 6)
        self.assertEqual(sum(r.own for r in sample.stats.values()), 22)
        self.assertEqual(sample.stats['active'].within, 4)

    def test_refuse_lost_steps_and_bad_nesting(self):
        for line in [
            'Scoped overflow',
            '',
            self.line().replace('1000 0 ', '1000 1 '),
            self.line().replace('1000 0 ', '0 0 '),
            self.line().replace('/1/10000', '/4/10000'),
            self.line().replace('/6000', '/5000'),
            self.line() + ' events=1/1/0/0/0',
            self.line().replace('step=', 'missing='),
            self.line().replace('=3/20000', '=3/2000'),
            self.line().replace('detect=', 'typo='),
            self.line().replace('100000/0/0/0', '100000/1/100000/100000'),
        ]:
            with self.subTest(line=line), self.assertRaises(ValueError):
                scoped.parse([line])
        with self.assertRaises(ValueError):
            scoped.parse([self.line(), self.line()])

    def test_select_by_end_tick_and_find_detection_peak(self):
        rows = [self.line(i * 1000000) for i in range(1, 21)]
        rows[9] = 'Scoped 10000000 1000 0 step=1/100000/0/0/0 detect=1/23000/1/23000/23000'
        window = scoped.window(scoped.parse(rows), 5000000, 15000000)
        self.assertEqual(len(window), 10)
        self.assertEqual(scoped.peak(window).end, 10000000)
        self.assertEqual(scoped.peak(window).stats['events'].ms, 0)
        with self.assertRaises(ValueError):
            scoped.window(scoped.parse(rows[11:]), 5000000, 15000000)
