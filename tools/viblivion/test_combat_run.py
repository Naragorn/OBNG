"""Contract of the two flat runners, without starting either game."""

import os
import subprocess
import tempfile
import unittest
from pathlib import Path

import combat


class RunnerTest(unittest.TestCase):
    def test_exit_sweep_follows_the_last_checkpoint(self):
        classic = self.plan('classic-no-walkers', 'exits')
        self.assertIn('console-at sweep player.StopCombatAlarmOnActor', classic)
        self.assertTrue(classic.endswith('mark end150\nwait 2\nmark sweep\nwait 2'))
        self.assertEqual(
            self.plan('native', 'exits'), self.plan('native', 'guards') + ';142:player.StopCombatAlarmOnActor'
        )
        for variant, value, status in (('native', '2', 0), ('classic', '1', 2), ('native', '5', 2)):
            run = subprocess.run(
                ['bash', str(Path(__file__).with_name('combat-run.sh')), variant, 'exits', '--plan'],
                env=dict(os.environ, COMBAT_STOP=value),
                check=False,
                capture_output=True,
                text=True,
            )
            self.assertEqual(run.returncode, status)
            if not status:
                self.assertIn(f'General:iCombatStop={value}', run.stderr)

    def test_guard_scenario_replaces_one_group_in_each_of_the_two_largest_waves(self):
        for variant in ('native', 'classic-no-walkers'):
            baseline = self.plan(variant, 'stress')
            trial = self.plan(variant, 'guards')
            self.assertEqual(trial.count('player.placeatme 0018B118 5 '), 2)
            self.assertEqual(trial.count('player.placeatme 00069AD1 5 '), 28)
            self.assertEqual(trial.replace('0018B118', '00069AD1'), baseline)
        rows = [
            mark
            for _, mark, commands in combat.events(False, True, True)
            if any('0018B118' in command for command in commands)
        ]
        self.assertEqual(rows, ['wave100', 'wave150'])

    def test_observe_late_reactions_without_extra_spawns(self):
        for variant in ('native', 'classic-player'):
            run = subprocess.run(
                ['bash', str(Path(__file__).with_name('combat-run.sh')), variant, 'stress', '--plan'],
                env=dict(os.environ, COMBAT_LONG='1'),
                check=True,
                capture_output=True,
                text=True,
            )
            if variant == 'native':
                self.assertIn('duration=184', run.stderr)
                self.assertEqual(run.stdout.strip(), combat.native(False, True))
            else:
                self.assertEqual(run.stdout.strip(), combat.classic(False, True).strip() + '\nwait 40')

    def test_lookup_is_native_only(self):
        for variant, value, status in (
            ('native', '3', 0),
            ('classic', '1', 2),
            ('native', '5', 0),
            ('native', '6', 0),
            ('native', '8', 0),
            ('native', '9', 2),
        ):
            run = subprocess.run(
                ['bash', str(Path(__file__).with_name('combat-run.sh')), variant, 'stress', '--plan'],
                env=dict(os.environ, COMBAT_LOOKUP=value),
                check=False,
                capture_output=True,
                text=True,
            )
            self.assertEqual(run.returncode, status)
            if not status:
                self.assertIn(f'General:iCombatLookup={value}', run.stderr)

    def test_mod_arms_preserve_schedule(self):
        baseline = self.plan('classic-player', 'stress')
        for variant in ('classic-no-walkers', 'classic-walkers', 'classic-no-moo', 'classic-moo'):
            self.assertEqual(self.plan(variant, 'stress'), baseline)
        self.assertEqual(self.run_plan('classic-typo', 'stress').returncode, 2)

    def test_isolate_mods_in_slot(self):
        walkers = 'OblivionWalkers.esp'
        moo = "Maskar's Oblivion Overhaul.esp"
        other = 'Other.esp'
        disabled = [
            arg
            for s in ['Rise', 'Replace', 'Horde', 'Guards', 'Safeguard']
            for arg in ('--plugin-set', f'OblivionWalkers.ini:{s}:Enabled=0')
        ]
        with tempfile.TemporaryDirectory() as tmp:
            player = Path(tmp) / 'player'
            official = Path(tmp) / 'official'
            official.write_bytes(b'Oblivion.esm\r\n')
            player.write_bytes(f'# list\r\nOblivion.esm\r\n{other}\r\n{moo}\r\n{walkers}'.encode())

            def opts(mode, status=0):
                result = subprocess.run(
                    [
                        'bash',
                        '-euc',
                        'source "$1"; opts=(); classic_options opts "$2" "$3" "$4"; printf "%s\\n" "${opts[@]}"',
                        'test',
                        str(Path(__file__).with_name('combat-options.sh')),
                        mode,
                        str(player),
                        str(official),
                    ],
                    check=False,
                    capture_output=True,
                    text=True,
                )
                self.assertEqual(result.returncode, status, result.stderr)
                return result.stdout.strip().splitlines()

            self.assertEqual(opts('classic-player'), [])
            self.assertEqual(opts('classic-moo'), ['--plugin-off', other, '--plugin-off', walkers, *disabled])
            self.assertEqual(opts('classic-no-moo'), ['--plugin-off', moo])
            self.assertEqual(opts('classic-walkers'), ['--plugin-off', other, '--plugin-off', moo])
            self.assertEqual(opts('classic-no-walkers'), ['--plugin-off', walkers, *disabled])
            self.assertEqual(
                opts('classic'), ['--plugin-off', other, '--plugin-off', moo, '--plugin-off', walkers, *disabled]
            )
            player.write_text('Oblivion.esm')
            for mode in ('classic-no-walkers', 'classic-moo', 'classic-no-moo', 'classic-walkers'):
                opts(mode, 2)
            player.write_text(other)
            opts('classic', 2)

    def test_native_renderer_override_and_capture_gate(self):
        script = Path(__file__).with_name('combat-run.sh')
        for engine, value, status in (('native', '0', 0), ('classic', '0', 2), ('native', '2', 2)):
            result = subprocess.run(
                ['bash', str(script), engine, 'stress', '--plan'],
                check=False,
                env=dict(os.environ, COMBAT_RHI_WORKERS=value),
                text=True,
                capture_output=True,
            )
            self.assertEqual(result.returncode, status)
            if status == 0:
                self.assertIn('Display:iRHIWorkerThreads=0', result.stderr)
        self.assertIn('VK_ERROR_DEVICE_LOST', script.read_text())

    def test_refuse_bad_cache_mode(self):
        run = subprocess.run(
            ['bash', str(Path(__file__).with_name('combat-run.sh')), 'native', 'stress', '--plan'],
            check=False,
            env=dict(os.environ, DETECTION_CACHE='4'),
            capture_output=True,
        )
        self.assertEqual(run.returncode, 2)

    def run_plan(self, engine, mode):
        script = Path(__file__).with_name('combat-run.sh')
        return subprocess.run(
            ['bash', str(script), engine, mode, '--plan'],
            check=False,
            text=True,
            capture_output=True,
            env=dict(os.environ, PYTHONDONTWRITEBYTECODE='1'),
        )

    def plan(self, engine, mode):
        result = self.run_plan(engine, mode)
        self.assertEqual(result.returncode, 0, result.stderr)
        return result.stdout.strip()

    def test_plans(self):
        for mode in ('default', 'idle', 'stress'):
            args = (mode == 'idle', mode == 'stress')
            self.assertEqual(self.plan('native', mode), combat.native(*args))
            self.assertEqual(self.plan('classic', mode), combat.classic(*args).strip())
            self.assertEqual(self.plan('classic-player', mode), combat.classic(*args).strip())

    def test_refuse_unknown_mode(self):
        self.assertEqual(self.run_plan('classic', 'custom').returncode, 2)
        self.assertEqual(self.run_plan('broken', 'stress').returncode, 2)

    def test_select_isolated_plugin_pair(self):
        script = Path(__file__).with_name('combat-run.sh')
        result = subprocess.run(
            ['bash', str(script), 'classic-player', 'default', '--plan'],
            check=True,
            capture_output=True,
            text=True,
            env=dict(os.environ, COMBAT_PLUGIN_DIR='/tmp/candidate'),
        )
        self.assertIn('/tmp/candidate/OBNG.dll', result.stderr)
        self.assertIn('/tmp/candidate/OBNG.ini', result.stderr)

    def test_keep_harness_shots_even_if_ini_saved_at_exit(self):
        runner = (Path(__file__).parents[1] / 'viblivion-run.sh').read_text()
        self.assertIn('HarnessShot_', runner)

    def test_stack_recording_is_explicit(self):
        runner = (Path(__file__).parents[1] / 'viblivion-run.sh').read_text()
        self.assertIn('"${PERF:-}" == stack', runner)
        self.assertIn('--call-graph dwarf,8192', runner)
        self.assertIn('--user-callchains', runner)
        combat_runner = Path(__file__).with_name('combat-run.sh').read_text()
        self.assertIn('-s "$capture"', combat_runner)
        self.assertIn('-s "$result/Harness.log"', combat_runner)
        self.assertIn('perf record -F 999 -e cycles:u', runner)

    def test_checkpoints(self):
        for _, name, commands in combat.events(False, True):
            if name.startswith('check'):
                self.assertEqual(commands, ['tdt'])
        self.assertEqual(combat.shots(), '50,72,94,116,138')
