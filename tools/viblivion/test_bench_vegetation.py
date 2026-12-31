"""The private early path must explicitly activate for the exact shader set."""
import unittest
from paired_plan import preset
from vegetation_checks import activation
from vegetation_report import variant
from vegetation_overlay import select_blended, proof
from bench_plan import HERE


class Early(unittest.TestCase):
    def test_isolation(self):
        for vr in (True, False):
            for mode in ('early', 'early-grass', 'early-leaves', 'early-proof'):
                trial = preset(b'', True, vr, early=mode)
                for key, enabled in [('Grass', mode != 'early-leaves'), ('Leaves', mode != 'early-grass'),
                                     ('Proof', mode == 'early-proof')]:
                    setting = f'bBenchEarly{key}={int(enabled)}\r\n'.encode()
                    self.assertEqual(trial.count(setting), 1)
                    trial = trial.replace(setting, b'')
                self.assertEqual(trial, preset(b'', True, vr))
        for args in (dict(geometry='grass'), dict(alpha='alpha'), dict(release=True), dict(profile=True)):
            with self.assertRaises(ValueError):
                preset(b'', True, True, early='early-proof', **args)
        with self.assertRaises(ValueError):
            preset(b'', False, False, early='early')

    def test_guard(self):
        grass = 'EarlyStage grass ready proof=0\n'
        leaves = 'EarlyStage leaves ready proof=0\n'
        activation(grass+leaves, 'early')
        activation(leaves, 'early-leaves')
        activation(grass, 'early-grass')
        activation((grass+leaves).replace('=0', '=1')+'AlphaProof tag=15\n', 'early-proof')
        for log in ('', grass, leaves, grass+leaves+'EarlyStage fallback\n', grass+leaves+'AlphaProof',
                    grass+leaves+'shader compile failed', (grass+leaves).replace('=0', '=1')):
            with self.assertRaises(ValueError):
                activation(log, 'early')
        with self.assertRaises(ValueError):
            activation(grass+leaves, 'early-leaves')
    def test_control_exclusions(self):
        base = dict(engine='native', profile=False, options='RenderThread=1')
        self.assertEqual(variant(base, False), 'off')
        self.assertEqual(variant(dict(base, previous=True), False), 'previous')
        for change in (dict(previous=True, early='early'), dict(alpha='alpha'), dict(geometry='grass'),
                       dict(release=True), dict(profile=True), dict(reference=True)):
            with self.assertRaises(ValueError):
                variant({**base, **change}, False)

    def test_blended_receipt(self):
        normal = proof((HERE/'AlphaProof.inc').read_text())
        extra = select_blended(normal)
        more = [line for line in extra.splitlines() if line not in normal.splitlines()]
        self.assertEqual(len(more), 1)
        self.assertIn('grass && !a.rs[D3DRS_ALPHABLENDENABLE]', more[0])
        self.assertIn('::vegetation::proof()', more[0])
        with self.assertRaises(ValueError):
            select_blended('')
