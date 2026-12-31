"""Class A replay and timing separation for the alpha specialization."""
import io
import unittest

from alpha_report import conditions, differential
from alpha_overlay import shader
from paired_plan import preset
from paired_report import plan


class Alpha(unittest.TestCase):
    def test_conditions(self):
        out = io.StringIO()
        host = dict(freq1_input=dict(mean=1500e6, worst=1600e6), VmSwap=dict(mean=512, worst=2048),
                    temp1_input=dict(mean=61000), power1_average=dict(mean=14e6))
        conditions([dict(name='trial', vr=True, positions={'road': (1, 2, 3)},
                         scenes={'road': dict(host=host)})], out)
        self.assertEqual(out.getvalue().splitlines()[-1], 'trial,xr,road,1,2,3,1500.0,1600.0,61.0,14.0,0.5,2.0')

    def test_isolation(self):
        for vr in (True, False):
            for flag in ('alpha', 'alpha-proof'):
                trial = preset(b'', True, vr, alpha=flag)
                for key, value in (('Alpha', 1), ('AlphaProof', int(flag == 'alpha-proof'))):
                    field = f'bBench{key}={value}\r\n'.encode()
                    self.assertEqual(trial.count(field), 1)
                    trial = trial.replace(field, b'')
                self.assertEqual(trial, preset(b'', True, vr))
        for args in (dict(geometry='grass'), dict(release=True), dict(profile=True)):
            with self.assertRaises(ValueError):
                preset(b'', True, True, alpha='alpha-proof', **args)
        with self.assertRaises(ValueError):
            preset(b'', False, False, alpha='alpha')
        with self.assertRaises(ValueError):
            preset(b'', True, True, alpha='both')

    def test_proof(self):
        line = 'AlphaProof tag=406 func=5 size=1280x800 touched=3 colour=0 depth=0\n'
        good = line+line.replace('406', '15').replace('func=5', 'func=7')
        data = differential(good+line.replace('touched=3', 'touched=0'), plan.DESKTOP)
        self.assertEqual(data['pairs'][405], 2)
        self.assertEqual(data['painted'][405], 1)
        for log in ('', line, good.replace('touched=3', 'touched=0'), good+'AlphaProof snapshot failed\n',
                    good.replace('depth=0', 'depth=1'), good.replace('colour=0', 'colour=1'),
                    good.replace('func=5', 'func=9'), good.replace('1280', '1281')):
            with self.assertRaises(ValueError):
                differential(log, plan.DESKTOP)

    def test_rewrite(self):
        result = shader('int func = rs.miscI.x;')
        self.assertIn('d3d_alpha_on == 1 ? rs.miscI.x : d3d_alpha_on', result)
        for invalid in ('', 'int func = rs.miscI.x;'*2):
            with self.assertRaises(ValueError):
                shader(invalid)
