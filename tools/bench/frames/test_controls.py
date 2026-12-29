from contextlib import redirect_stderr, redirect_stdout
import io
import unittest
from unittest.mock import patch
from dataclasses import replace

import controls as check


def declared(*names):
    return ''.join(f"- plugin under test: /test/{f} (0123456789abcdef) put into the slot's plugin folder\n"
                   for f in names)


def loaded(*names):
    return ''.join(f"plugin Z:\\test\\{f} (00000003 test 00000001) loaded correctly\n" for f in names)


class ControlsTest(unittest.TestCase):
    def test_dll_order_and_settings(self):
        obvr = declared('OBVR.dll', 'OBVR.ini')
        both = obvr + declared('OBNG.dll', 'OBNG.ini')
        extra = "- plugin setting: [Route] PathPoll=2 in the slot's OBNG.ini\n"
        stock = loaded('obvr.dll')
        full = loaded('OBNG.dll', 'OBVR.dll')
        a = check.plugins(obvr, stock)
        b = check.plugins(both + extra, full)
        self.assertEqual(a[:2], (None, None))
        self.assertEqual(a[2:], b[2:])
        self.assertEqual(b[1], check.Preset('0123456789abcdef', ('[Route] PathPoll=2',), 0))
        c = check.plugins(both + extra, loaded('obvr.dll', 'obng.dll'))
        self.assertNotEqual(c[1], b[1])
        for files, report in ((both, stock), (obvr, full), (both, full + stock),
                              (obvr + declared('OBNG.ini'), stock), (obvr + extra, stock),
                              (obvr + declared('OBVR.DLL'), stock), (obvr.replace('abc', 'xx'), stock)):
            with self.assertRaises(ValueError):
                check.plugins(files, report)

    def test_explicit_presets(self):
        common = check.Controls('script', 'save', (), 'device', 'mode', (), (), 15000000)
        a = (None, None, common)
        off, on = check.Preset('off', (), 0), check.Preset('on', (), 0)
        b, c = ('same', off, common), ('same', on, common)
        presets = ['off', 'on']
        for order in [[a, b, c], [a, b, c, c, b, a]]:
            check.validate(order, presets)
            with self.assertRaises(ValueError):
                check.validate(order)
        for wrong in [[a, c, b], [a, b], [a, b, b], [a, b, c, b, c, a], [b, b, c],
                      [a, b, ('other', on, common)], [a, b, ('same', replace(on, index=1), common)],
                      [a, ('same', replace(off, overrides=('x',)), common), c],
                      [a, b, ('same', on, replace(common, power=12000000))]]:
            with self.assertRaises(ValueError):
                check.validate(wrong, presets)
        with self.assertRaises(ValueError):
            check.validate([a, b, b], ['off', 'off'])

    def test_paired_runs(self):
        common = check.Controls('script', 'save', ('settings',), 'device', 'mode', (), (), 15000000)
        ini = check.Preset('same', (), 0)
        a, b, c = (None, None, common), ('one', ini, common), ('two', ini, common)
        for order in [[a, b], [a, b, c], [a, c, c, a], [a, b, c, c, b, a]]:
            check.validate(order)
        for wrong in [[a], [b, c], [a, a], [a, b, b], [a, b, c, a],
                      [a, b, c, b, c, a], [a, b, ('two', replace(ini, digest='new'), common)]]:
            with self.assertRaises(ValueError):
                check.validate(wrong)
        for key in vars(common):
            with self.assertRaisesRegex(ValueError, key):
                check.validate([a, b, ('two', ini, replace(common, **{key: None}))])

    def test_arena(self):
        data = 'status=6 found=64 sent=64 after=64 acknowledged=0 expected=64 tick=32'
        marks = {'wave50': 31, 'opening50': 33}
        self.assertEqual(check.arena(data, marks, 64), 32)
        for wrong in ('', data + '.1', data + 's', data + '\nextra=1', data + ' sent=64',
                      data.removesuffix(' tick=32'), data.replace('6 ', '5 '),
                      data.replace('32', '31'), data.replace('32', '33'),
                      *(data.replace(k+'=64', k+'=50') for k in ('found', 'sent', 'after', 'expected'))):
            with self.assertRaises((ValueError, KeyError)):
                check.arena(wrong, marks, 64)

    def test_ac_and_cap(self):
        data = ('tick,pid,VmRSS,RssAnon,VmHWM,VmSwap,cpu_ticks,io_read_bytes,ac,power1_cap\n'
                '10,3,400,300,500,0,9,10,1,15000000\n'
                '20,3,400,300,500,0,9,10,1,15000000\n')
        marks = {'ready': 10, 'finish': 20}
        self.assertEqual(check.supply(io.StringIO(data), marks), 15000000)
        for wrong in (data.replace(',1,15', ',0,15', 1), data.replace('15000000', '0'),
                      data.replace('15000000', '12000000', 1), data.replace('20,3', '19,3')):
            with self.assertRaises(ValueError):
                check.supply(io.StringIO(wrong), marks)

    def test_external_gaps_are_diagnostics_only(self):
        ticks = [1, 20000001, 30000001, 40000001, 61000001]
        marks = {'first': ticks[1], 'last': ticks[3]}
        def sample(values):
            return io.StringIO(
                'tick,pid,VmRSS,RssAnon,VmHWM,VmSwap,cpu_ticks,io_read_bytes,ac,power1_cap\n' +
                ''.join(f'{t},1,30,20,40,0,9,10,1,15000000\n' for t in values))
        with self.assertRaisesRegex(ValueError, 'before first mark'):
            check.supply(sample(ticks), marks)
        gaps = []
        self.assertEqual(check.supply(sample(ticks), marks, outside_gaps=gaps), 15000000)
        self.assertEqual(len(gaps), 2)
        self.assertIn('2.0000000 s at 1..20000001 ending 0.000 s before first mark', gaps[0])
        self.assertIn('2.1000000 s at 40000001..61000001 starting 0.000 s after last mark', gaps[1])
        for bad in [ticks[:1]+ticks[2:], ticks[:2]+ticks[3:], ticks[:3]+ticks[4:]]:
            with self.assertRaisesRegex(ValueError, 'overlapping'):
                check.supply(sample(bad), marks, outside_gaps=[])
        for bad in [ticks[:1]+ticks, [ticks[1], *ticks]]:
            with self.assertRaisesRegex(ValueError, 'did not advance'):
                check.supply(sample(bad), marks, outside_gaps=[])
        for field in [',12,10,', ',9,11,']:
            reset = sample(ticks).getvalue().replace(',9,10,', field, 1)
            with self.assertRaisesRegex(ValueError, 'counter reset'):
                check.supply(io.StringIO(reset), marks, outside_gaps=[])

    def test_comparison_does_not_pass_on_partial_coverage(self):
        common = check.Controls('script', 'save', (), 'device', 'mode', (), (), 15000000)
        def synthetic(path, allow_missing, actors, *, outside_gaps):
            if path.name == 'a1':
                outside_gaps.append('gap before scenario')
                return None, None, common
            return 'test', check.Preset('ini', (), 0), common
        err, out = io.StringIO(), io.StringIO()
        with patch.object(check, 'read', synthetic), patch('sys.argv', ['controls', 'a1', 'b1']):
            with redirect_stderr(err), redirect_stdout(out), self.assertRaises(SystemExit) as result:
                check.main()
        self.assertEqual(result.exception.code, 2)
        self.assertIn('controls agree only between marks', err.getvalue())
        self.assertIn('a1 gap before scenario', err.getvalue())
        self.assertNotIn('Recorded controls agree', out.getvalue())
