"""The variant must be exclusive, active, and distinguishable from a proof run."""

import csv
import io
import unittest
from geometry_report import gpu_export
from geometry_checks import counters, differential
from paired_plan import preset


def totals(*active):
    def row(kind):
        n = int(kind in active)
        return f'Geometry {kind} draws={n} changed={n} empty=0 faces={n*12} removed={n}\n'
    return ''.join(map(row, ('layer', 'fused', 'grass')))


class Geometry(unittest.TestCase):
    def test_isolation(self):
        for vr in (True, False):
            original = preset(b'', True, vr)
            for name in ('land', 'grass', 'both', 'proof'):
                trial = preset(b'', True, vr, geometry=name)
                for key, enabled in [('Land', name != 'grass'), ('Grass', name != 'land'),
                                     ('GeometryProof', name == 'proof')]:
                    setting = f'bBench{key}={int(enabled)}\r\n'.encode()
                    self.assertEqual(trial.count(setting), 1)
                    trial = trial.replace(setting, b'')
                self.assertEqual(trial, original)
        with self.assertRaises(ValueError):
            preset(b'', True, True, geometry='both', release=True)
        with self.assertRaises(ValueError):
            preset(b'', True, True, geometry='proof', profile=True)
        with self.assertRaises(ValueError):
            preset(b'', False, False, geometry='land')
        with self.assertRaises(ValueError):
            preset(b'', True, False, geometry='lands')

    def test_profile_only_adds_timestamps(self):
        for vr in (True, False):
            for name in (None, 'land', 'grass', 'both'):
                plain = preset(b'', True, vr, geometry=name)
                profile = preset(b'', True, vr, profile=True, geometry=name)
                for key in (b'bProfilePhases', b'bVkProfile'):
                    self.assertIn(key+b'=1', profile.splitlines())
                    profile = profile.replace(key+b'=1', key+b'=0')
                self.assertEqual(profile, plain)

    def test_gpu_export_separates_present_and_game_counters(self):
        sink = io.StringIO()
        with self.assertRaises(ValueError):
            gpu_export([dict(profile=False)], sink)
        keys = ('gpu_ms', 'gpu_scene', 'gpu_water', 'gpu_offscreen', 'gpu_post', 'gpu_other',
                'draws', 'fence_ms', 'ring_kb', 'ring_overflows')
        vk = {k: dict(n=99, mean=2.1, worst=5.3) for k in keys}
        scene = dict(vk=vk, host={'freq1_input': {'mean': 1500000000}}, game={'n': 100})
        sink = io.StringIO()
        gpu_export([dict(name='trial', profile=True, vr=True, options='test', scenes={'road': scene})], sink)
        row, = csv.DictReader(io.StringIO(sink.getvalue()))
        self.assertEqual((row['mode'], row['presents'], row['gpu_mhz']), ('xr', '99', '1500.0'))
        self.assertEqual((row['gpu_scene_mean'], row['gpu_scene_worst']), ('2.100', '5.300'))

    def test_gates(self):
        land, grass = totals('layer', 'fused'), totals('grass')
        counters(land, 'land')
        counters(grass, 'grass')
        for log in ('', land, grass, land+grass, totals('grass', 'fused')):
            with self.assertRaises(ValueError):
                counters(log, 'both')
        kinds = ('layer', 'fused', 'grass')
        good = totals(*kinds)
        counters(good, 'both')
        proof = good + ''.join(f'GeometryProof {k} 1280x800 kept=7 touched=4 colour=0 depth=0\n' for k in kinds)
        differential(proof)
        with self.assertRaises(ValueError):
            counters(proof, 'both')
        for bad in (proof+'GeometryProof failed\n', proof.replace('colour=0', 'colour=1', 1),
                    proof.replace('depth=0', 'depth=2'), proof.replace('touched=4', 'touched=0', 1), good):
            with self.assertRaises(ValueError):
                differential(bad)
