import unittest
from pathlib import Path
from tempfile import TemporaryDirectory

import combat
import combat_report as report


class ReportTest(unittest.TestCase):
    def test_guard_spawns_are_valid_only_in_the_explicit_scenario(self):
        records = [
            (t, cmd)
            for t, mark, commands in combat.events(False, True, True)
            if mark.startswith('wave')
            for cmd in commands
        ]
        self.assertEqual(report.wave_starts(records, guards=True)[150], 120)
        with self.assertRaises(ValueError):
            report.wave_starts(records)

    def test_device_loss_invalidates_a_capture_even_with_a_normal_quit(self):
        with TemporaryDirectory() as tmp:
            path = Path(tmp)
            (path / 'Harness.log').write_text(self.log('stress'))
            (path / 'stdout.log').write_text('Vulkan: vkQueueSubmit2 failed: VK_ERROR_DEVICE_LOST (-4)\n')
            with self.assertRaisesRegex(ValueError, 'Vulkan device loss'):
                list(report.native_windows(path, 'stress'))

    def test_require_classic_commands_in_the_game_log(self):
        events = {name: t for t, name, _ in combat.events(False)}
        lines = []
        for line in combat.classic(False, True).splitlines():
            if line.startswith('console-at '):
                _, mark, command = line.split(' ', 2)
                lines.append(f'HandScript: console "{command}" handed to the game (t={events[mark]}.00 s)')
        log = '\n'.join(sorted(lines, key=lambda s: float(s.split('(t=')[1].split()[0])))
        report.check_classic_commands(log, 'stress')
        for mode, data in [
            ('default', log),
            ('stress', log.replace('setgs', 'failed')),
            ('stress', log.replace('CloseAllMenus', 'skip')),
        ]:
            with self.assertRaises(ValueError):
                report.check_classic_commands(data, mode)

    def test_main_thread_samples_by_period_and_actual_wave(self):
        events = [
            '  14/14  15.049: 4000 112 before() (Oblivion)',
            '  14/14  15.050:   10 113 NiNode::GetObjectByName(char const*) (Oblivion)',
            '  14/15  16.000:   90 114 worker() (Oblivion)',
            '  14/14  17.000:   20 115 [unknown] ([unknown])',
            '  14/14  20.000:   10 113 NiNode::GetObjectByName(char const*) (Oblivion)',
            '  14/14  25.050: 4000 116 after() (Oblivion)',
        ]
        result = report.main_samples(events, {10: 10.05})
        samples, periods = result[10]
        self.assertEqual(samples, 3)
        self.assertEqual(periods['NiNode::GetObjectByName'], 20)
        self.assertEqual(periods.total(), 40)
        with self.assertRaises(ValueError):
            report.main_samples(events, {10: 80.0})

    def test_require_complete_native_phase_data(self):
        samples = [
            {'t_ms': str(1000 + i * 10), 'in_world': '1', 'ai': '3', 'render': '6', 'anim': '1'} for i in range(1000)
        ]
        self.assertEqual(report.phase_details(samples, 1, 11, 1000), ['ai=3.000', 'anim=1.000', 'render=6.000'])
        for bad in ([], samples[200:], samples[:-100], samples[:200] + samples[300:]):
            with self.assertRaises(ValueError):
                report.phase_details(bad, 1, 11, 1000)
        samples[0]['in_world'] = '0'
        with self.assertRaises(ValueError):
            report.phase_details(samples, 1, 11, 1000)

    def test_require_menu_checks_at_both_sides_of_window(self):
        state = 'FlyCam: off - menu mode 0, menu up 0, controls inactive'
        log = f'HandScript: mark wave10 (t=32)\n{state}\nHandScript: mark check10 (t=48)\n{state}'
        report.check_classic_play(log, 10)
        for bad in (
            log.replace('mode 0', 'mode 1', 1),
            log.replace('up 0', 'up 1'),
            log.replace('check10', 'other'),
            log.replace('FlyCam:', 'Menu pause: behind menu Loading\nFlyCam:'),
        ):
            with self.assertRaises(ValueError):
                report.check_classic_play(bad, 10)

    def test_exact_capture_start(self):
        with TemporaryDirectory() as tmp:
            path = Path(tmp)
            (path / 'mangohud-start.txt').write_text('1234.263060177')
            self.assertAlmostEqual(report.capture_start(path, 1234), 1234.263060177)
            for value in ('0', 'nan', '1236.1', '1233'):
                (path / 'mangohud-start.txt').write_text(value)
                with self.assertRaises(ValueError):
                    report.capture_start(path, 1234)

    def test_reject_idle_mislabeled_as_default(self):
        with self.assertRaises(ValueError):
            report.native_starts(self.log('idle'), 'default')

    def test_require_setup_before_timing(self):
        for log in (
            self.log().replace('setangle z 0', 'setangle z 180'),
            self.log().replace('KeepRunning 1', 'KeepRunning 0'),
            self.log().replace('setgs fVanity', 'bad fVanity'),
            self.log().replace('Tamriel -27 -3', 'Tamriel -27 3'),
        ):
            with self.assertRaises(ValueError):
                report.native_starts(log, 'stress')

    def test_reject_delay_or_interruption(self):
        for log in (
            self.log().replace('44.01 console:', '49.01 console:', 1),
            self.log().replace('44.01 console:', '100.0 console:', 1),
        ):
            with self.assertRaises(ValueError):
                report.native_starts(log, 'stress')

    def log(self, mode='stress'):
        lines = ['12.000 in world', '22.001 console: KeepRunning 1']
        for t, _, cmds in combat.events(mode == 'idle', mode == 'stress'):
            for cmd in cmds:
                lines.append(f'{12 + t + 0.01} console: {cmd}')
        if mode == 'idle':
            lines.append('37.000 con: All Combat AI processing is Off')
        cap = 200 if mode == 'stress' else 10
        lines.append(f'37.000 con: GameSetting iNumberActorsInCombatPlayer >> {cap}')
        return '\n'.join(lines + ['156.000 quit'])

    def test_wave_start(self):
        for mode in ('default', 'idle', 'stress'):
            times = report.native_starts(self.log(mode), mode)
            self.assertAlmostEqual(times[10], 32.01)
            self.assertAlmostEqual(times[150], 120.01)

    def test_reject_bad_runs(self):
        for log in (
            self.log().replace('>> 200', '>> 10'),
            self.log().replace('quit', 'crash'),
            self.log().replace('placeatme', 'unrelated', 1),
            self.log() + '\nCompiled script not saved!',
        ):
            with self.assertRaises(ValueError):
                report.native_starts(log, 'stress')

    def test_reject_gaps_even_with_nominal_sum(self):
        with self.assertRaises(ValueError):
            combat.summary([(i / 100, 10, 1) for i in [*range(500), *range(300, 500), *range(700, 1000)]], 0, 10)

    def test_accept_only_known_flat_diagnostic(self):
        log = 'Config: Render.Enabled=0 GameFrame=1 Stereo=none\nHandScript: finished'
        problem = "Problems:\n- the stand-in's headset is not the one asked for - missing in the log: x\n\nNotes:"
        self.assertIn('headset', report.flat_status(problem, log))
        for bad in (problem.replace('x', 'x\n- crash'), 'Problems:\n- timeout\n\nNotes:'):
            with self.assertRaises(ValueError):
                report.flat_status(bad, log)
        with self.assertRaises(ValueError):
            report.flat_status(problem, log.replace('Stereo=none', 'Stereo=dual'))
