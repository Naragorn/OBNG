"""Vulkan counter samples must pair by draw, not by CSV order."""
from collections import Counter
import io
import unittest

from fragment_report import check_comparison, collect, records, summarize, draw_states, ROW
from paired_plan import preset
from vegetation_checks import probe_ini


def sample(mode, count, serial=9, state=55, prims=10):
    return 17, prims, count, 405, state, serial, mode


class Fragments(unittest.TestCase):
    def test_sums_and_zero_coverage(self):
        rows = [sample(1, 200), sample(0, 100), sample(2, 0), sample(0, 50, 0, 63)]
        rows += [sample(mode, 0, 8) for mode in range(3)]
        data = collect(rows, {17})
        self.assertEqual(summarize(data, {17}, 405), [405, 1, 3, 30, 150, 50, 150, 2, 1, 100, 200, 0, 50])
        with self.assertRaises(ValueError):
            summarize(data, {17, 18}, 405)

    def test_live_depth_states(self):
        rows = [sample(1,200),sample(0,100),sample(2,0),sample(0,0,0,63),
                sample(0,0,0,9),sample(0,0,0,2),sample(0,0,0,8)]
        rows += [(17,1,1,14,15,0,0), (18,1,1,405,15,0,0)]
        states = Counter()
        data = collect(rows, {17,18},states)
        self.assertEqual(draw_states(states,{17},405,data[1]),[5,3,2,2,3,1])
        self.assertEqual(draw_states(states,{17},14,data[1]),[1,1,1,1,1,1])
        with self.assertRaises(ValueError):
            draw_states(Counter(),{17},405,data[1])

    def test_broken_control(self):
        for bad in [[], [sample(1, 4)], [sample(2, 0, state=63)], [sample(2, 0, prims=3)],
                    [sample(2, 0, serial=8)], [sample(2, 0, serial=0)], [sample(3, 1)]]:
            with self.assertRaises(ValueError):
                collect([sample(0, 3), sample(1, 4)] + bad, {17})
        for state in (0, 183):
            with self.assertRaises(ValueError):
                collect([sample(i, 1, state=state) for i in range(3)], {17})

    def test_probe_quality_and_exclusion(self):
        base = dict(engine='native', profile=True, options='RenderThread=1')
        for vr in (True, False):
            for choice in (None, 'early'):
                ini = preset(b'', True, vr, profile=True, early=choice)
                actual = probe_ini(ini, dict(base, early=choice))
                key = b'bBenchFragmentProbe=1\r\n'
                self.assertEqual(actual.count(key), 1)
                self.assertEqual(actual.replace(key, b''), ini)
                self.assertEqual(probe_ini(actual, base), actual)
        for override in (dict(engine='classic'), dict(profile=False), dict(options='RenderThread=0'),
                         dict(early='early-proof'), dict(early='early-leaves'), dict(geometry='both'),
                         dict(alpha='alpha'), dict(release=True), dict(previous=True), dict(validation='core')):
            with self.assertRaises(ValueError):
                probe_ini(b'', base | override)

    def test_paired_probes(self):
        common = dict.fromkeys(('binary', 'kernel', 'cpu', 'files', 'runtime', 'shaders', 'glyphs',
                                'assets', 'plan', 'paired_plan', 'runner'), 'same')
        runs = [dict(common, fragment_probe=True, vr=i >= 2, early='early' if i % 2 else None,
                     started=2*i, finished=2*i+1) for i in range(4)]
        check_comparison(reversed(runs))
        quad = [r | dict(early=None,quad='quad') if r['early'] else r for r in runs]
        check_comparison(quad)
        with self.assertRaises(ValueError):
            check_comparison(runs[:2]+quad[2:])
        with self.assertRaises(ValueError):
            check_comparison(runs[:3]+[runs[3] | dict(quad='quad')])
        for change in (dict(binary='drift'), dict(started=1), dict(started=8), dict(early=None),
                       dict(early='early-proof'), dict(fragment_probe=False), dict(vr=False), dict(vr='desktop')):
            with self.assertRaises(ValueError):
                check_comparison(runs[:3]+[runs[3] | change])
        with self.assertRaises(ValueError):
            check_comparison(runs[:3])

    def test_trace(self):
        blob = ROW.pack(1, 0, 0, 0, 0, 0, 0)+ROW.pack(*sample(0, 12))
        self.assertEqual(list(records(io.BytesIO(blob))), [sample(0, 12)])
        for short in (b'', blob[:-1], ROW.pack(0, 0, 0, 0, 0, 0, 0)):
            with self.assertRaises(ValueError):
                list(records(io.BytesIO(short)))
