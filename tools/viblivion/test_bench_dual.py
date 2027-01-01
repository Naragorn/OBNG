"""The AMD permission changes shader execution mode only, and stays isolated."""
import unittest
from fragment_report import check_comparison
from paired_plan import preset
from paired_run import diagnostic_mode
from vegetation_checks import activation, coverage_ini, dual_ini, selected, pair_ini, probe_ini
from vegetation_report import variant

BASE = dict(engine='native', profile=False, options='RenderThread=1', dual='dual')


class Dual(unittest.TestCase):
    def test_preset(self):
        for vr in (True,False):
            initial = preset(b'', True, vr)
            for mode in ('dual','dual-proof'):
                data = dual_ini(initial,dict(BASE,dual=mode))
                for line in (b'bBenchDualDepth=1\r\n', f'bBenchEarlyProof={int(mode=="dual-proof")}\r\n'.encode()):
                    self.assertEqual(data.count(line),1)
                    data = data.replace(line,b'')
                self.assertEqual(data,initial)
        for override in (dict(dual='dual-grass'),dict(early='early'),dict(quad='quad'),dict(fog='fog'),
                         dict(geometry='both'),dict(coverage=True),dict(engine='classic'),dict(alpha='alpha'),
                         dict(previous=True),dict(reference=True),dict(options='RenderThread=0'),dict(release=True)):
            with self.assertRaises(ValueError):
                dual_ini(b'', BASE | override)
        for field in ('profile','shader_pairs','fragment_probe','validation'):
            with self.assertRaises(ValueError):
                dual_ini(b'', BASE | dict(dual='dual-proof') | {field:1})

    def test_selections(self):
        self.assertEqual(variant(BASE,False),'dual')
        profile = dict(BASE,profile=True)
        pair_ini(b'',dict(profile,shader_pairs=1))
        probe_ini(b'',profile)
        with self.assertRaises(ValueError):
            coverage_ini(b'',profile)
        for bad in (dict(dual='quad'),dict(early='dual'),dict(quad='dual'),dict(dual='dual',early='early')):
            with self.assertRaises(ValueError):
                selected(bad)
        self.assertIsNone(diagnostic_mode('dual',fragment_probe=True))
        self.assertIsNone(diagnostic_mode('dual',shader_pairs=2))
        self.assertEqual(diagnostic_mode('dual',shader_validation='sync'),'sync')
        for flag in (dict(shader_pairs=1),dict(fragment_probe=True),dict(shader_validation='core')):
            with self.assertRaises(ValueError):
                diagnostic_mode('dual-proof',**flag)

    def test_activation(self):
        grass = 'DualStage grass ready proof=0\n'
        leaves = 'DualStage leaves ready proof=0\n'
        activation(grass+leaves,'dual')
        activation((grass+leaves).replace('=0','=1')+'AlphaProof tag=15\n','dual-proof')
        for case in (grass, leaves, (grass+leaves).replace('Dual','Early'),
                     grass+leaves+'DualStage fallback\n',grass+leaves+'AlphaProof'):
            with self.assertRaises(ValueError):
                activation(case,'dual')

    def test_comparison(self):
        fields = ('binary','kernel','cpu','files','runtime','shaders','glyphs','assets','plan','paired_plan','runner')
        runs = [dict(dict.fromkeys(fields,'same'),fragment_probe=True,vr=i >= 2,started=2*i,finished=2*i+1,
                     dual='dual' if i % 2 else None) for i in range(4)]
        check_comparison(runs)
        for change in (dict(dual='dual-proof'),dict(dual=None,quad='quad'),dict(early='early'),dict(dual=None)):
            with self.assertRaises(ValueError):
                check_comparison(runs[:3]+[runs[3] | change])
