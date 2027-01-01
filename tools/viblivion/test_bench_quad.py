"""The quad trial cannot opt either pass into the rejected fog specialization."""
import unittest
from paired_plan import QUAD, preset
from paired_run import check_candidate, diagnostic_mode
from vegetation_checks import activation, pair_ini, probe_ini, coverage_ini
from vegetation_report import variant
from shader_pair_report import decode, WORK


class Quads(unittest.TestCase):
    def test_quality(self):
        for vr in (True, False):
            for mode in QUAD:
                trial = preset(b'', True, vr, quad=mode)
                for key, enabled in [('QuadGrass',True), ('EarlyLeaves',mode != 'quad-grass'),
                                     ('EarlyProof',mode == 'quad-proof')]:
                    setting = f'bBench{key}={int(enabled)}\r\n'.encode()
                    self.assertEqual(trial.count(setting),1)
                    trial = trial.replace(setting,b'')
                self.assertEqual(trial, preset(b'', True, vr))
        for args in (dict(geometry='grass'), dict(alpha='alpha'), dict(release=True), dict(profile=True),
                     dict(early='early'), dict(fog='fog')):
            with self.assertRaises(ValueError):
                preset(b'', True, True, quad='quad-proof', **args)
        for rejected in ('fog','fog-grass','fog-leaves'):
            with self.assertRaisesRegex(ValueError,'failed the image check'):
                check_candidate(rejected)

    def test_activation(self):
        grass = 'QuadStage grass ready proof=0\n'
        leaves = 'EarlyStage leaves ready proof=0\n'
        activation(grass+leaves,'quad')
        activation(grass,'quad-grass')
        activation((grass+leaves).replace('=0','=1')+'AlphaProof tag=15\n','quad-proof')
        for bad in (grass, leaves, grass+leaves+'QuadStage fallback', grass+leaves+'EarlyStage grass ready proof=0',
                    (grass+leaves).replace('Early','Fog'), (grass+leaves).replace('Quad','Fog')):
            with self.assertRaises(ValueError):
                activation(bad,'quad')

    def test_validation(self):
        for layer in ('core','sync'):
            self.assertEqual(diagnostic_mode(layer),layer)
            for family in ('quad','early'):
                self.assertEqual(diagnostic_mode(family,shader_validation=layer),layer)
                self.assertIsNone(diagnostic_mode(family,fragment_probe=True))
            for invalid in (None,'fog-leaves','quad-proof','profile','quad-grass','core','sync'):
                with self.assertRaises(ValueError):
                    diagnostic_mode(invalid,shader_validation=layer)
            for flag in (dict(gpu_profile=True),dict(fragment_probe=True),dict(shader_pairs=1)):
                with self.assertRaises(ValueError):
                    diagnostic_mode('quad',shader_validation=layer,**flag)
        with self.assertRaises(ValueError):
            diagnostic_mode('quad',shader_validation='other')

    def test_receipt(self):
        base = dict(engine='native', profile=True, options='RenderThread=1', quad='quad')
        self.assertEqual(variant(base,True),'quad')
        pair_ini(b'',base | dict(shader_pairs=2))
        self.assertIn(b'bBenchFragmentProbe=1', probe_ini(b'',base))
        for override in (dict(early='early'), dict(quad='quad-proof'), dict(quad='quad-grass')):
            with self.assertRaises(ValueError):
                probe_ini(b'', base | override)
        with self.assertRaises(ValueError):
            coverage_ini(b'',base)
        with self.assertRaises(ValueError):
            variant(base | dict(fog='fog'),True)
        keyed = WORK.pack(123,12,1,0,1,0)
        plain = WORK.pack(456,32,1,0,0,0)
        decode(plain+keyed,2,True,True)
        with self.assertRaises(ValueError):
            decode(keyed+keyed,2,True,True)
