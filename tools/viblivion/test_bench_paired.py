"""Regression cases for the OpenXR integration and paired scene gates."""

import unittest

from merge_xr import resolve
import paired_plan as pair
from paired_checks import classic_script, native_script, position, render_thread
from paired_report import deliveries, score
from paired_validation import validation


def example_classic():
    lines = []
    for t, tag, group in pair.events(False):
        lines.append(f'HandScript: mark {tag} (t={t}, tick {t*10**7})')
        if tag.removesuffix('end') in pair.LOCATIONS:
            x, y, z = pair.LOCATIONS[tag.removesuffix('end')]
            lines.append(f'RoomFollow: at the mark - not following, the feet at {x} {y} {z},')
            lines.append('Free aim: at the mark - off; the view turned -0.0 tilted 0.0,')
        lines.extend(f'HandScript: console "{cmd}" handed to the game' for cmd in group)
    return '\n'.join(lines)


def example_native():
    lines = ["0.5 load 'OBVRHarnessTall': started", '1.0 in world', '1.1 god mode on']
    for t, tag, commands in pair.events(True):
        for cmd in commands:
            if cmd == 'Heading 0':
                x, y, z = pair.LOCATIONS[tag.removesuffix('end')]
                lines.append(f'{t+1}.0 player at {x} {y} {z} (cell {x//4096},{y//4096}) heading 0')
            if cmd.startswith('set '):
                lines.append(f'{t+1}.0 con: set global >> {cmd.split()[-1]}.00')
            lines.append(f'{t+1}.0 console: {cmd}')
    return '\n'.join(lines+[f'{pair.QUIT+1}.0 quit'])


class Paired(unittest.TestCase):
    def test_quality(self):
        for vr in (True, False):
            a, b = [pair.preset(b'[Display]\r\nbFSR=1\r\n', engine, vr) for engine in (True, False)]
            for section, settings in pair.quality().items():
                for key, value in settings.items():
                    if vr and key.startswith('iSize '):
                        continue
                    for ini in (a, b):
                        self.assertIn(f'{key}={value}'.encode(), ini.splitlines(), section)
                        self.assertEqual(sum(r.startswith((key+'=').encode()) for r in ini.splitlines()), 1)
            self.assertNotIn(b'bFSR=1', a+b)

    def test_stationary_observer(self):
        template = b'[Controls]\r\nbUse Joystick=1\r\n'
        for native in (False, True):
            for vr in (False, True):
                ini = pair.preset(template, native, vr)
                self.assertEqual(ini.count(b'bUse Joystick='), 1)
                self.assertIn(b'bUse Joystick=0', ini.splitlines())

    def test_stereo_switch(self):
        for native, vr in [(False, False), (False, True), (True, False)]:
            with self.assertRaises(ValueError):
                pair.preset(b'', native, vr, release=True)
        a = pair.preset(b'', True, True)
        b = pair.preset(b'', True, True, release=True)
        self.assertIn(b'bBenchStereoRelease=1', b)
        self.assertEqual(a, b.replace(b'bBenchStereoRelease=1\r\n', b''))

    def test_brackets(self):
        lo, xyz = classic_script(example_classic())
        self.assertEqual(lo['market'], (22000000000, 34000000000))
        t, native = native_script(example_native())
        self.assertEqual(xyz, native)
        self.assertEqual(t, 1000000000)

    def test_bad_anchors(self):
        for old, new in (('turned -0.0', 'turned 45'), ('mark market ', 'mark road '),
                         ('feet at 32309', 'feet at 0'), ('"tgm"', '"tcl"')):
            with self.assertRaises(ValueError):
                classic_script(example_classic().replace(old, new))
        for old, new in (('cell -27', 'cell -26'), ('heading 0', 'heading 26'), ('quit', 'timeout'),
                         ('19.0 console:', '23.0 console:'), ('12.00', '11.00')):
            with self.assertRaises(ValueError):
                native_script(example_native().replace(old, new))
        with self.assertRaises(ValueError):
            position('road', (-108021, -8487, 7115))

    def test_thread(self):
        enabled = 'opt RenderThread 1: set\n'
        start = 'RT: render thread start 0'
        render_thread(enabled+start, 'RenderThread=1')
        render_thread('opt RenderThread 0: set', 'RenderThread=0')
        for bad in [enabled, start, enabled+start+'\n'+start, enabled+start.replace('0', '1')]:
            with self.assertRaises(ValueError):
                render_thread(bad, 'RenderThread=1')
        with self.assertRaises(ValueError):
            render_thread('opt RenderThread 0: set\n'+start, 'RenderThread=0')

    def test_full_intervals(self):
        rows = [(i*10**6,) for i in [1, 3, 5, 6, 11, 12, 14]]
        result = score(rows, 2000000, 11000000)
        self.assertEqual((result['n'], result['worst']), (3, 5))
        self.assertAlmostEqual(result['mean'], 8/3)
        with self.assertRaises(ValueError):
            score(rows, 0, 12000000)

    def test_pair_edges(self):
        events = [dict(present_id=i, start_tick=i*10-1, end_tick=i*10, status='0', event_type='present')
                  for i in range(1, 8)]
        records = [dict(present_id=i, delivered_mode='world_dual', status='0') for i in range(1, 8)]
        self.assertEqual(deliveries(events, records, 20, 60)['n'], 4)
        for incomplete in (events[:2]+events[3:], events[::-1], events[:2]+events[1:]):
            with self.assertRaises(ValueError):
                deliveries(incomplete, records, 20, 60)
        records[5]['delivered_mode'] = 'mono'
        with self.assertRaises(ValueError):
            deliveries(events, records, 20, 60)

    def test_validation(self):
        clean = 'total: 0 errors, 0 warnings\n'
        early = clean+'[W] vertex\n'
        self.assertEqual(validation(clean), 0)
        self.assertEqual(validation(early+'total: 0 errors, 10 warnings\n'), 10)
        for log in ('', early, early+clean, '[E] invalid\n'+clean, 'total: 1 errors, 0 warnings'):
            with self.assertRaises(ValueError):
                validation(log)

    def test_merge_shape(self):
        block = '<<<<<<< vr\nstereo\n=======\nthread\n>>>>>>> upstream\n'
        self.assertEqual(resolve(block, ['both']), 'stereo\nthread\n')
        self.assertEqual(resolve(block, ['upstream']), 'thread\n')
        for actions in ([], ['unknown'], ['both']*2):
            with self.assertRaises(ValueError):
                resolve(block, actions)


if __name__ == '__main__':
    unittest.main()
