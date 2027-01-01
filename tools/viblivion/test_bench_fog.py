"""Verify independent fog controls, exact worker keys, and replay isolation."""
import unittest
from bench_plan import HERE
from fog_adapter import sample_both
from paired_plan import preset, FOG
from vegetation_checks import activation, fog_bindings, compiled_programs
from vegetation_report import variant
from vegetation_overlay import proof


class FogTrial(unittest.TestCase):
    def test_isolation(self):
        for vr in (True, False):
            for mode in FOG:
                ini = preset(b'', True, vr, fog=mode)
                for key, enabled in [('Grass', mode != 'fog-leaves'), ('Leaves', mode != 'fog-grass'),
                                     ('Proof', mode == 'fog-proof')]:
                    setting = f'bBenchFog{key}={int(enabled)}\r\n'.encode()
                    self.assertEqual(ini.count(setting), 1)
                    ini = ini.replace(setting, b'')
                self.assertEqual(ini, preset(b'', True, vr))
        for args in (dict(geometry='grass'), dict(alpha='alpha'), dict(release=True), dict(profile=True),
                     dict(early='early')):
            with self.assertRaises(ValueError):
                preset(b'', True, True, fog='fog-proof', **args)
        with self.assertRaises(ValueError):
            preset(b'', False, False, fog='fog')
        with self.assertRaises(ValueError):
            preset(b'', True, False, fog='early')
        base = dict(engine='native', profile=False, options='RenderThread=1', fog='fog')
        self.assertEqual(variant(base, False), 'fog')
        for change in (dict(previous=True), dict(early='early')):
            with self.assertRaises(ValueError):
                variant(base | change, False)

    def test_bindings(self):
        raw = 'FogBind reference={} alpha=1 enabled={} table={} key={}\n'
        def pair(enabled, table, key):
            return raw.format(1,enabled,table,1) + raw.format(0,enabled,table,key)
        a, b = pair(0,3,17), pair(1,0,33)
        self.assertEqual(fog_bindings(a+b, 2), [17,33])
        for bad in (a, a+b+b, a+pair(1,3,1), a+pair(1,0,17), a+pair(0,0,1),
                    a+b.replace('enabled=1','enabled=0',1), a+b.replace('reference=1','reference=0'),
                    a+b+'FogBind truncated'):
            with self.assertRaises(ValueError):
                fog_bindings(bad, 2)

    def test_compiled_programs(self):
        rows = [f'EarlyCompiled bytes={s}\n' for s in (1861,2109,2608,3128,3221,3762)]
        log = ''.join(rows)
        self.assertEqual(len(compiled_programs(log+rows[1])),6)
        for incomplete in ('', ''.join(rows[1:]), log+'EarlyCompiled bytes=12\n'):
            with self.assertRaises(ValueError):
                compiled_programs(incomplete)

    def test_activation(self):
        log = 'FogStage grass ready proof=0\nFogStage leaves ready proof=0\n'
        activation(log, 'fog')
        activation(log.replace('=0','=1')+'AlphaProof tag=15\nFogBind reference=1\n','fog-proof')
        for bad in (log+'FogBind diagnostic', log+'EarlyStage grass ready proof=0\n', log+'FogStage fallback'):
            with self.assertRaises(ValueError):
                activation(bad,'fog')
        with self.assertRaises(ValueError):
            activation(log,'early')

    def test_alternating_grass(self):
        normal = proof((HERE/'AlphaProof.inc').read_text())
        extra = sample_both(normal)
        self.assertIn('paintedAlpha[1] != 1', extra)
        self.assertIn('::vegetation::proof() && grass', extra)
        with self.assertRaises(ValueError):
            sample_both('')
