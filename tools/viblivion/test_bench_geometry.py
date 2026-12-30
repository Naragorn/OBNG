"""The variant must be exclusive, active, and distinguishable from a proof run."""

import unittest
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
        for kwargs in (dict(profile=True), dict(release=True)):
            with self.assertRaises(ValueError):
                preset(b'', True, True, geometry='both', **kwargs)
        with self.assertRaises(ValueError):
            preset(b'', False, False, geometry='land')
        with self.assertRaises(ValueError):
            preset(b'', True, False, geometry='lands')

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
