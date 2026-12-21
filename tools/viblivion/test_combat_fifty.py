import subprocess
import unittest
from pathlib import Path

import combat
import combat_fifty as f


class FiftyTest(unittest.TestCase):
    def test_same_crowd_two_views(self):
        for mode in ('fifty', 'fifty-idle'):
            schedule = list(combat.fifty(mode == 'fifty-idle'))
            runner = str(Path(__file__).with_name('combat-run.sh'))
            for engine in ('classic', 'native'):
                result = subprocess.run(
                    ['bash', runner, engine, mode, '--plan'], check=True, capture_output=True, text=True
                )
                self.assertIn('duration=108', result.stderr)
                plan = result.stdout
                self.assertEqual(plan.count('player.placeatme 00069AD1 5 '), 10)
                self.assertEqual(plan.count('tcai'), int(mode == 'fifty-idle'))
                self.assertIn('setgs iNumberActorsInCombatPlayer 200', plan)
                for t, mark, commands in schedule:
                    for command in commands:
                        prefix = f'{t}:' if engine == 'native' else f'console-at {mark} '
                        self.assertIn(prefix + command, plan)
                self.assertIn('player.setangle z 180', plan)
                self.assertIn('tdt', plan)
            self.assertEqual([t for t, _, cmd in schedule if 'tdt' in cmd], [103, 106])


class WindowTest(unittest.TestCase):
    def test_native_clock_uses_finished_frames_instead_of_start_of_world(self):
        raw = [{'t_ms': t, 'in_world': str(int(t > 0))} for t in (0, 10, 20, 30, 40)]
        phases = [{'t_ms': t, 'in_world': str(int(t > 1000))} for t in (1000, 1010, 1020, 1029, 1040, 1050)]
        self.assertAlmostEqual(f.frame_origin(raw, phases), 1.0)
        with self.assertRaises(ValueError):
            f.frame_origin(raw, phases[:2] + phases[3:])
        with self.assertRaises(ValueError):
            f.frame_origin(raw, phases[:2])

    def test_require_every_step_including_straddling_runs(self):

        log = ['Crowd 10 100 1 4 50 50', 'Crowd 110 190 5 9 50 50', 'Crowd 200 300 10 15 48 48']
        self.assertEqual(f.coverage(log, 50, 180), {(50, 50)})
        self.assertEqual(f.coverage(log, 80, 260), {(50, 50), (48, 48)})
        for bad in (log[1:], log[:2], log[::2], log + log, ['Crowd 0 300 1 9 51 50']):
            with self.assertRaises(ValueError):
                f.coverage(bad, 50, 260)

    def test_only_complete_frames_in_window(self):

        rows = [(i / 100, 10.0, 1) for i in range(101)]
        self.assertEqual(f.distribution(rows, 0, 1)['frames'], 100)
        self.assertEqual(f.distribution(rows, 0, 1)['miss60'], 0)
        with self.assertRaises(ValueError):
            f.distribution(rows[:40] + rows[41:], 0, 1)
        with self.assertRaises(ValueError):
            f.distribution(rows[:40] + [(0.40, 10, 0)] + rows[41:], 0, 1)

    def test_require_exact_counts(self):

        self.assertTrue(f.on_target({(48, 50), (50, 50)}, False))
        self.assertFalse(f.on_target({(50, 50), (49, 49)}, False))
        self.assertFalse(f.on_target({(50, 50), (49, 51)}, False))
        self.assertFalse(f.on_target(set(), False))
        self.assertTrue(f.on_target({(0, 0)}, True))
        self.assertFalse(f.on_target({(0, 1)}, True))

    def test_schedule_must_match(self):

        script = combat.native_plan(combat.fifty(False))
        log = '1.000 in world\n2.000 con: GameSetting iNumberActorsInCombatPlayer >> 200\n'
        log += ''.join(
            f'{float(t) + 1:.3f} console: {c}\n' for t, c in (key.split(':', 1) for key in script.split(';'))
        )
        log += '109.000 quit\n'
        self.assertEqual(f.schedule(log, False, True)['wave50'], 33)
        for old, new in ((' setgs ', ' setgm '), ('200\n', '10\n'), ('109.000 quit', ''), ('33.000', '57.000')):
            with self.assertRaises(ValueError):
                f.schedule(log.replace(old, new), False, True)

    def test_exact_slice_rejects_transitions_and_long_gaps(self):

        frames = [(i / 100, 10.0, 1) for i in range(7)]
        counts = [(0.00, 0.02, 50, 50), (0.03, 0.03, 49, 49), (0.04, 0.06, 50, 50)]
        stats = f.exact_slice(frames, counts, 0, 0.06)
        self.assertEqual(stats['frames'], 4)
        self.assertAlmostEqual(stats['longest_s'], 0.02)
        self.assertEqual(f.exact_slice(frames, [(0, 0.06, 40, 49)], 0, 0.06), {})
        self.assertEqual(f.exact_slice(frames, [(0, 0, 49, 50), (0.06, 0.06, 48, 50)], 0, 0.06), {})

    def test_native_gpu_alignment(self):

        frames = [(0, 1, 1)] + [(i / 100, 10 + i % 6, 1) for i in range(1, 151)]
        frames[80] = (0.80, 63, 1)
        gpu = [{'frame': i + 1, 'cpu_ms': t} for i, t in enumerate([99, 98] + [row[1] for row in frames])]
        self.assertEqual(f.align_gpu(frames, gpu), 2)
        with self.assertRaises(ValueError):
            f.align_gpu(frames, gpu[:-4] + gpu[-3:])
        with self.assertRaises(ValueError):
            f.align_gpu(frames, [{'frame': r['frame'], 'cpu_ms': 10} for r in gpu])

    def test_profile_keeps_state_changes_and_pipeline_counts_in_their_window(self):
        keys = [
            'gpu_ms',
            'gpu_scene',
            'draws',
            'draw_cpu_ms',
            'submit_ms',
            'present_ms',
            'fence_ms',
            'lock_wait_ms',
            'flush_wait_ms',
            'state_calls',
            'state_cpu_ms',
            'deduped_calls',
            'pipelines_created',
            'shaders_compiled',
        ]
        frames = [(i / 100, 10.0, 1) for i in range(4)]
        gpu = [dict.fromkeys(keys, i) | {'cpu_ms': 10} for i in range(5)]
        info = f.gpu_stats(frames, gpu, 0.01, 0.03, 1)
        for key in keys:
            self.assertEqual(info[key], 2.5)
        with self.assertRaises(ValueError):
            f.gpu_stats(frames, gpu, 0.01, 0.03, 4)

    def test_long_hold_adds_two_late_views_without_extra_spawns(self):
        plan = combat.native_plan(combat.fifty(False, hold=True))
        self.assertIn('122:player.setangle z 0;139:player.setangle z 180;155:tdt', plan)
        self.assertEqual(plan.count('placeatme'), 10)
        runner = str(Path(__file__).with_name('combat-run.sh'))
        r = subprocess.run(
            ['bash', runner, 'native', 'fifty-hold', '--plan'], check=True, capture_output=True, text=True
        )
        self.assertEqual(r.stdout.strip(), plan)
        self.assertIn('duration=160', r.stderr)

    def test_analysis_excludes_turns_and_debug_overlay(self):

        script = combat.native_plan(combat.fifty(False, hold=True))
        log = '1.000 in world\n2.000 con: GameSetting iNumberActorsInCombatPlayer >> 200\n'
        log += ''.join(
            f'{float(t) + 1:.3f} console: {c}\n' for t, c in (key.split(':', 1) for key in script.split(';'))
        )
        log += '161.000 quit\n'
        marks = f.schedule(log, False, True)
        self.assertEqual(f.windows(marks)[-2:], [('late', 128, 138), ('reverse', 144, 154)])
        with self.assertRaises(ValueError):
            f.windows(marks | {'reverse50': 137})

    def test_time_render_children_separately(self):
        script = Path(__file__).with_name('combat-census.sh').read_text()
        for tag in ('world', 'cull', 'finish', 'present'):
            self.assertIn('=' + tag, script)

    def test_exact_native_component_intervals(self):

        lines = [f'CombatTiming {1000 * i} {1000 * (i + 1)} 100 0 combat=5000000/5000' for i in range(6)]
        counts = [(n / 100, n / 100, 49, 49 if n <= 50 or n > 330 else 50) for n in range(601)]
        cost = f.breakdown.Costs()
        self.assertEqual(f.native_buckets(lines, counts, 0, 6, cost), [(1.0, 3.0)])
        self.assertEqual(cost.steps, 200)
        self.assertEqual(cost.calls['combat'], 10000)
        self.assertEqual(cost.milliseconds['combat'], 10)
        self.assertEqual(f.native_buckets(lines, counts, 3, 6), [])
        with self.assertRaises(ValueError):
            f.native_buckets(lines + lines, counts, 0, 6)
        with self.assertRaises(ValueError):
            f.native_buckets([line.replace(' 0 combat', ' 1 combat') for line in lines], counts, 0, 6)

    def test_explicit_interval_must_stay_inside_a_single_span(self):

        frames = [(i / 100, 10.0, 1) for i in range(101)]
        counts = [(0.0, 0.39, 48, 50), (0.40, 0.49, 47, 49), (0.5, 1.0, 48, 50)]
        marks = [(0.0, 0.3), (0.5, 0.8)]
        selected = f.interval_stats(frames, marks)
        self.assertEqual(selected['frames'], 60)
        with self.assertRaises(ValueError):
            f.interval_stats(frames, [(0.0, 0.3), (0.2, 0.8)])
        self.assertEqual(
            f.native_buckets(
                [
                    'CombatTiming 0 300 30 0 combat=88/1500',
                    'CombatTiming 300 500 20 0 combat=88/999',
                    'CombatTiming 500 800 30 0 combat=88/1500',
                ],
                counts,
                0,
                1.0,
            ),
            marks,
        )

    def test_classic_parent_times_are_not_added_twice(self):
        cost = f.breakdown.Costs()
        cost.steps = 10
        cost.milliseconds.update(
            step=210,
            swap=125,
            world=120,
            draw=116,
            process=65,
            high=61,
            skeleton=24,
            detect=3,
            combat=1,
            scripts=4,
            cellanim=5,
            anim=5,
            present=2,
            havok=4,
            move=3,
            sound=1,
            effects=1,
        )
        cost.calls.update(combat=500)
        split = f.classic_parts(cost)
        self.assertAlmostEqual(split['step_other'], 0.4)
        self.assertAlmostEqual(split['swap_other'], 0.7)
        self.assertEqual(split['combat_updates'], 50)
        del cost.milliseconds['draw']
        with self.assertRaises(ValueError):
            f.classic_parts(cost)

    def test_longest_classic_breakdown_stays_within_one_view_and_fight(self):
        counts = [(0.01, 1.15, 50, 50), (1.16, 1.17, 47, 49), (1.18, 3.9, 48, 50)]
        frames = [(i / 100, 10.0, 1) for i in range(401)]
        lines = [
            f'Timed spike: step 10.000 ms ending at tick {i * 100000} - combat 1.000 ms (50 calls),'
            for i in range(401)
        ]
        values = f.classic_exact(lines, frames, counts, 0, 3.84)
        self.assertEqual((values['exact_start'], values['exact_end']), (1.2, 3.8))
        self.assertEqual(values['exact_steps'], 260)
        self.assertEqual(values['exact_updates'], 13000)
        self.assertEqual(values['bucket_frames'], 260)
        self.assertEqual(values['exact_combat'], 1.0)
        self.assertEqual(f.classic_exact(lines, frames, counts, 0.4, 1.18), {})
        self.assertEqual(f.classic_exact(lines, frames, [], 0, 3), {})
