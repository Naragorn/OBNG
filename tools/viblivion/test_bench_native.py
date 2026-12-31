"""Negative controls for the native benchmark. No game, credentials or hardware."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import bench_frames as metrics
import bench_native as native
from bench_overlay import attribute_submits
import bench_plan as plan
import bench_report as report


def good_log(stress=True):
    lines = [f"99.000 load '{plan.SAVE}': started", '100.000 in world', '100.000 god mode on']
    for at, cmd in plan.commands(stress):
        tick = f'{100+at}.000'
        if cmd == 'Heading 0':
            x, y, z, a, b = report.MARKET if at < 36 else report.ROAD
            lines.append(f'{tick} player at {x} {y} {z} (cell {a},{b}) heading 0')
        if cmd.startswith('getgs '):
            lines.append(f'{tick} con: GameSetting iNumberActorsInCombatPlayer >> 200')
        if cmd.startswith('set '):
            lines.append(f'{tick} con: set global >> {cmd.split()[-1]}.00')
        lines.append(f'{tick} console: {cmd}')
    return '\n'.join([*lines, ('195.002 quit' if stress else '168.001 quit'), '195.002 pump avg 1'])


class TestPlan(unittest.TestCase):
    def test_schedule(self):
        log = good_log()
        self.assertEqual(report.script(log, True), 100_000_000_000)
        self.assertEqual(log.count('player.placeatme 00069AD1 5 '), 10)
        self.assertNotIn('tcai', log)
        for before, after in [('heading 0', 'heading 90'), ('in world', 'menu'),
                              ('32309', '32509'), ('cell -27,-3', 'cell -26,-3'),
                              ('>> 200', '>> 10'), ('>> 12.00', '>> 23.00'),
                              ('195.002 quit', '194.002 quit'), ('quit', 'Compiled script not saved!'),
                              ('player.placeatme', 'player.disable'), ('168.000', '177.000')]:
            with self.subTest(before=before), self.assertRaises(ValueError):
                report.script(log.replace(before, after, 1), True)

    def test_baseline(self):
        log = good_log(False)
        self.assertEqual(report.script(log), 100_000_000_000)
        self.assertNotIn('placeatme', log)
        self.assertNotIn('iNumberActorsInCombatPlayer', log)
        with self.assertRaises(ValueError):
            report.script(good_log())

    def test_preset(self):
        template = b'[GENERAL]\r\n; legacy \x96\r\n[Display]\r\niSIZE w = 640\r\n'
        for vr in (True, False):
            for profile in (True, False):
                data = plan.preset(template, vr, profile)
                self.assertEqual(plan.preset(data, vr, profile), data)
                self.assertEqual(data.lower().count(b'isize w'), 1)
                self.assertIn(b'; legacy \x96', data)
                self.assertIn(f'iHeadset={int(vr)}'.encode(), data)
                self.assertIn(f'bVkProfile={int(profile)}'.encode(), data)
        with self.assertRaises(ValueError):
            plan.preset(template + b'[display]\n', True, False)

    def test_isolation(self):
        for vr in (True, False):
            args = native.command(Path('/rootdir'), Path('/unique'), vr)
            self.assertIn('--unshare-net', args)
            self.assertIn('HOME', args)
            self.assertEqual(args[args.index('/rootdir/input/Data')-1], '--ro-bind')
            self.assertEqual('XR_RUNTIME_JSON' in args, vr)
            self.assertNotIn('Steam', str(args))

    def test_distinct_inputs(self):
        meta = dict.fromkeys(('fork', 'kernel', 'cpu', 'files', 'runtime', 'binary',
                              'assets', 'shaders', 'glyphs', 'plan', 'runner'), 'same')
        report.compatible(meta, dict(meta, vr=True))
        for key in meta:
            with self.subTest(key=key), self.assertRaises(ValueError):
                report.compatible(meta, {**meta, key: 'drift'})

    def test_submit_overlay(self):
        rows = ['']*152 + ['    s.frame = m_uiPresents;\n']
        attribute_submits(rows)
        self.assertIn('(bEndsFrame ? 0 : 1)', rows[-1])
        with self.assertRaises(ValueError):
            attribute_submits(rows)


class TestTimings(unittest.TestCase):
    def test_frame_ends(self):
        rows = [(t*10**6, 1, 50, 50) for t in (0, 40, 50, 60, 90)]
        selected = metrics.window(rows, 20*10**6, 60*10**6)
        result = metrics.frames(selected)
        self.assertEqual(result['fps'], 50)
        self.assertEqual(result['over90'], 1)
        self.assertEqual(result['p99'], 40)
        self.assertEqual(metrics.participation(selected)['targets']['at_least_50'], 3)
        for bad in ((0, 2, 0, 0), (0, 0, 0, 0), (0, 1, 51, 50), (0, 1, -1, 1)):
            with self.assertRaises(ValueError):
                metrics.participation([*selected, bad])
        with self.assertRaises(ValueError):
            metrics.window(rows, 1, 91*10**6)
        with self.assertRaises(ValueError):
            metrics.describe([1., float('nan')])

    def test_unqualified_wave_is_visible(self):
        host = [(3, dict.fromkeys(('VmRSS', 'VmHWM', 'VmSwap', 'gpu_busy_percent', 'mem_info_vram_used',
                                  'mem_info_gtt_used', 'freq1_input', 'temp1_input', 'power1_average'), '1'))]
        for n in (19, 49, 50):
            game = [(t, 1, n if t == 2 else 50, 50) for t in range(6)]
            stats = report.scene(game, None, host, None, 'wave', 1, 4)
            self.assertEqual(stats['qualified_50'], n == 50)
            with self.assertRaises(ValueError):
                report.scene(game, None, host, None, 'road', 1, 4)

    def test_export_preserves_streams_and_counts(self):
        scope = dict(game=metrics.frames([(0,), (10**7,)]),
                     stereo=metrics.frames([(0,), (2*10**7,)]),
                     cpu=dict(ai=metrics.describe([1., 2., 3.])))
        run = dict(name='example', vr=True, profile=True, scenes=dict(market=scope), pairs=25)
        game, stereo, ai = report.csv_rows([run])
        self.assertEqual(game[-3:], ['100.000000', 0, 0])
        self.assertEqual(stereo[-3:], ['50.000000', 1, 1])
        self.assertEqual(ai[6:9], ['cpu', 'ai', 3])
        self.assertEqual(ai[-3:], ['', '', ''])

    def test_profile_join(self):
        phases = [(i, dict(ai='2', in_world='1')) for i in range(10)]
        presents = [(i, i+10) for i in range(10)]
        gpu = {i: dict(gpu_ms='6', gpu_scene='4') for i in reversed(range(12, 16))}
        self.assertEqual(metrics.profile_stats((phases, presents, gpu), 1, 5)['vk']['gpu_ms']['n'], 4)
        gpu[14]['gpu_scene'] = '0'
        with self.assertRaises(ValueError):
            metrics.profile_stats((phases, presents, gpu), 1, 5)
        del gpu[14]
        with self.assertRaises(ValueError):
            metrics.profile_stats((phases, presents, gpu), 1, 5)


class TestFiles(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def test_device_loss_while_polling(self):
        path = self.root/'RHI.log'
        self.assertEqual(native.check_device(path, 0), 0)
        path.write_text('normal startup finished VK_ER')
        offset = native.check_device(path, 0)
        with path.open('a') as f:
            f.write('ROR_DEVICE_LOST')
        with self.assertRaises(RuntimeError):
            native.check_device(path, offset)

    def test_game_exclusion(self):
        proc = self.root/'123'
        proc.mkdir()
        (proc/'cwd').symlink_to(self.root)
        (proc/'cmdline').write_bytes(b'Z:\\Games\\OBLIVION.exe\0')
        self.assertEqual(native.games(self.root, self.root), proc)
        with self.assertRaises(RuntimeError):
            native.games(None, self.root)
        with self.assertRaises(RuntimeError):
            native.games(proc, self.root)

    def test_stereo_lifecycle(self):
        log = self.root/'standin-xr.log'
        good = ('swapchain 4036x3376,\n'*2 +
                'instance destroyed: 45 frames waited for, 45 begun, 45 ended, 45 of them shown, 0 calls refused')
        renderer = ('OpenXR: session focused\nOpenXR: two swapchains of 4036x3376\n'
                    'VR: stand-in OpenXR runtime 0.1.0 headset, 4036x3376 an eye\n')
        log.write_text(good)
        self.assertEqual(report.validate_stereo(self.root, renderer), 45)
        for wrong in ('OpenXR: off', 'OpenXR: acquire failed', 'nothing is shown'):
            with self.assertRaises(ValueError):
                report.validate_stereo(self.root, renderer+wrong)
        for bad in (good+' REFUSED', good.replace('45 ended', '44 ended'), good.replace('4036', '1920')):
            log.write_text(bad)
            with self.assertRaises(ValueError):
                report.validate_stereo(self.root, renderer)

    def test_desktop_requires_clean_shutdown_and_no_xr(self):
        folder = self.root/'bin'
        folder.mkdir()
        (self.root/'stdout.log').write_text('')
        path = folder/'RHI.log'
        gpu = 'Vulkan: GPU AMD Custom GPU 0932 (RADV VANGOGH)'
        text = (gpu+'\nVulkan: device created, back buffer 1280x800 fmt 22\n'
                'Vulkan: swapchain 1280x800, 3 images\n')
        path.write_text(text)
        with self.assertRaises(ValueError):
            report.renderer(folder, False, False)
        text += 'Vulkan: device and instance destroyed for exit\n'
        path.write_text(text)
        self.assertEqual(report.renderer(folder, False, False), (gpu, 0))
        for bad in ('OpenXR: session focused', 'VR: fallback', 'VK_ERROR_DEVICE_LOST',
                    'Vulkan: frame profiler on'):
            path.write_text(text+bad)
            with self.assertRaises(ValueError):
                report.renderer(folder, False, False)

    def test_bad_trace(self):
        path = self.root/'stereo.bin'
        row = metrics.ROW
        for t, second, n in ((100, 2, 2), (101, 3, 2), (101, 2, 0)):
            with path.open('wb') as f:
                f.truncate(metrics.CAPACITY*row.size)
                f.write(row.pack(0, n, 0, 0)+row.pack(100, 1, 0, 0)+row.pack(t, second, 0, 0))
            with self.assertRaises(ValueError):
                metrics.trace(path)
        path.write_bytes(b'')
        with self.assertRaises(ValueError):
            metrics.trace(path)

    def test_battery_requires_a_single_source_and_the_same_cap(self):
        path = self.root/'host.csv'
        data = 'tick,pid,ac,power1_cap\n10000000,1,0,15000000\n20000000,1,0,15000000\n'
        path.write_text(data)
        def read():
            return metrics.read_host(self.root, 11*10**8, 19*10**8, battery=True)

        self.assertEqual(len(read()), 2)
        for before, after in ((',1,0,', ',1,1,'), ('15000000', '12000000'), (',1,0,', ',1,-1,')):
            path.write_text(data.replace(before, after, 1))
            with self.assertRaises(ValueError):
                read()
        path.write_text(data.replace(',1,0,', ',1,1,'))
        with self.assertRaises(ValueError):
            read()

    def test_host_gaps_and_power(self):
        log = self.root/'host.csv'
        good = 'tick,pid,ac,power1_cap\n10000000,1,1,15000000\n20000000,1,1,15000000\n'
        log.write_text(good)
        self.assertEqual(len(metrics.read_host(self.root, 11*10**8, 19*10**8)), 2)
        for before, after in (('20000000', '50000000'), ('15000000', '10000000'), (',1,1,', ',1,0,')):
            log.write_text(good.replace(before, after))
            with self.assertRaises(ValueError):
                metrics.read_host(self.root, 11*10**8, 19*10**8)


if __name__ == '__main__':
    unittest.main()
