import os
import subprocess
import unittest
from pathlib import Path

import combat_probe as probe


class PeriodicTest(unittest.TestCase):
    def test_native_build_scopes_the_route(self):
        src = Path(__file__).resolve().parents[3] / 'viblivion/src'
        if not src.exists():
            self.skipTest('private fork is absent')
        name = 'Oblivion/AI/CombatController.cpp'
        raw = (src / name).read_bytes()
        for game in (True, False):
            with self.assertRaises(ValueError):
                probe.checked_source(raw + b' ', name, allies=True, game=game)
            code = probe.checked_source(raw, name, allies=True, game=game)
            self.assertEqual(code.count(' = ObngPeriodicAllies('), 1)
            self.assertEqual(code.count('SpectatorEventsRunning.GetActorsOnTeam('), 1)
            self.assertNotIn('obcost::', code)
            name2 = 'Oblivion/AI/SpectatorPackage.cpp'
            events = probe.checked_source((src / name2).read_bytes(), name2, allies=True, game=game)
            self.assertIn('#include "NativeAllies.h"', events)
            fps = probe.checked_source((src / 'FpsUnlock.cpp').read_bytes(), 'FpsUnlock.cpp', allies=True, game=game)
            self.assertIn('iPeriodicAllies:General', fps)
            self.assertEqual('ObngAllyStep(' in fps, not game)
            self.assertEqual('in_world,pc,total' in fps, not game)

    def test_overlap_is_a_separate_benchmark(self):
        src = Path(__file__).resolve().parents[3] / 'viblivion/src'
        if not src.exists():
            self.skipTest('private fork is absent')
        name = 'Oblivion/AI/SpectatorPackage.cpp'
        raw = (src / name).read_bytes()
        code = probe.checked_source(raw, name, allies=True, overlap=True)
        self.assertIn('#define OBNG_ALLIES_OVERLAP', code)
        self.assertNotIn('#define OBNG_ALLIES_OVERLAP', probe.checked_source(raw, name, allies=True))
        for options in ({'game': True, 'allies': True}, {'allies': False}):
            with self.assertRaises(ValueError):
                probe.checked_source(raw, name, overlap=True, **options)

    def test_only_native_ally_settings(self):
        for engine, value, status in (('classic', '1', 2), ('native', '5', 2), ('native', '3', 0)):
            run = subprocess.run(
                ['bash', str(Path(__file__).with_name('combat-run.sh')), engine, 'stress', '--plan'],
                check=False,
                env=dict(os.environ, PERIODIC_ALLIES=value),
                capture_output=True,
            )
            self.assertEqual(run.returncode, status)


class TraceTest(unittest.TestCase):
    def trace(self, mode=3):
        data = []
        for i in range(0, 1000, 4):
            body = '10001/1/0/0/0/0/10 9999/1/1/40/2/0/1 9999/1/1/20/2/0/1 10001/1/0/0/0/0/10'
            if mode == 4:
                body = ' '.join([body.split()[j] for j in (1, 0, 3, 2)])
            data.append(f'AllySteps {mode} {i} {5000000 + i * 10000} {body}')
        return data

    def test_windows_and_reversal(self):
        import combat_periodic as timing

        for mode in (3, 4):
            parsed = timing.parse(self.trace(mode))
            arms = timing.pairs(parsed, 5000000, 15000000)
            self.assertEqual(len(arms[0]), 500)
            self.assertEqual(sum(r.us for r in arms[1]), 4999500)
            self.assertEqual(sum(r.raw for r in arms[1]), 15000)
            self.assertEqual(sum(r.unique for r in arms[1]), 1000)
            self.assertEqual(len(timing.pairs(parsed, 5000001, 15000000)[0]), 498)
        rows = self.trace()
        with self.assertRaises(ValueError):
            timing.pairs(timing.parse(rows[:-40]), 5000000, 15000000)
        for bad in (rows[1], self.trace(4)[1], rows[2].replace('40/2/0', '1/2/0'), rows[2][:-4]):
            with self.assertRaises(ValueError):
                timing.parse(rows[:2] + [bad] + rows[3:])

    def test_per_call_uses_all_calls_and_excludes_shadow_mode(self):
        import combat_periodic as timing

        rows = timing.parse(['AllySteps 3 0 0 100/3/0/0/0/0/60 100/1/1/2/1/0/4'])
        self.assertEqual(timing.per_call(rows), '16.00')
        for field in ('3 0 0 100/0/0/0/0/0/0', '2 0 0 100/1/1/2/1/0/0'):
            self.assertEqual(timing.per_call(timing.parse(['AllySteps ' + field])), 'n/a')

    def test_partial_late_sample_keeps_whole_groups_and_reports_coverage(self):
        from contextlib import redirect_stdout
        from io import StringIO

        import combat_periodic as timing

        steps = timing.parse(self.trace(4))
        with self.assertRaises(ValueError):
            timing.pairs(steps, 5000001, 5080000)
        with redirect_stdout(StringIO()) as output:
            timing.late_sample(steps, 5000001, 5080000)
        self.assertIn('0.040 s', output.getvalue())
        self.assertIn('original steps=2 mean=10.0010', output.getvalue())
        self.assertIn('compact steps=2 mean=9.9990', output.getvalue())
        with self.assertRaises(ValueError):
            timing.late_sample(steps, 5000001, 5079999)

    def test_mark_the_overlap_fixture(self):
        import combat_periodic as timing

        self.assertEqual(timing.workload(['AllySteps 2 0 3344']), 'live')
        self.assertEqual(timing.workload(['AllyOverlap synthetic 63 references']), 'synthetic')

    def test_checks_cannot_hide_a_difference(self):
        import combat_periodic as timing

        line = 'AllySteps 2 0 300000000 10000/4/2/200/10/0/0'
        self.assertEqual(timing.parse([line])[0].raw, 200)
        with self.assertRaises(ValueError):
            timing.parse([line.replace('10/0/0', '10/1/0')])
