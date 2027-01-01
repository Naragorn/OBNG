"""The subgroup experiment must actually change the pipeline and nothing else."""
import unittest

from bench_plan import HERE
from paired_plan import preset
from paired_run import diagnostic_mode
from shader_pair_report import WORK, decode
from vegetation_checks import WAVE, activation, pair_ini, selected, wave_bindings, wave_ini
from wave_adapter import install

BASE = dict(engine='native', profile=False, options='RenderThread=1', wave='wave')


class Wave(unittest.TestCase):
    def test_quality(self):
        for vr in (True, False):
            for mode in WAVE:
                initial = preset(b'', True, vr)
                ini = wave_ini(initial, BASE | dict(wave=mode))
                for key, enabled in [('WaveGrass', mode != 'wave-leaves'), ('WaveLeaves', mode != 'wave-grass'),
                                     ('EarlyProof', mode == 'wave-proof')]:
                    line = f'bBench{key}={int(enabled)}\r\n'.encode()
                    self.assertEqual(ini.count(line), 1)
                    ini = ini.replace(line, b'')
                self.assertEqual(initial, ini)

    def test_rejections(self):
        for changes in (dict(engine='classic'), dict(coverage=True), dict(wave='wave-unknown'), dict(dual='dual'),
                        dict(previous=True), dict(geometry='grass'), dict(alpha='alpha'), dict(quad='quad'),
                        dict(wave='wave-proof', profile=True), dict(wave='wave-proof', validation='core')):
            with self.assertRaises(ValueError):
                wave_ini(b'', BASE | changes)
        for option in (dict(shader_pairs=1), dict(fragment_probe=True), dict(shader_validation='sync')):
            with self.assertRaises(ValueError):
                diagnostic_mode('wave-proof', **option)
        with self.assertRaises(ValueError):
            selected(BASE | dict(early='early'))
        self.assertIn(b'iBenchVegetationPairs=1', pair_ini(b'[Display]\n', BASE | dict(profile=True, shader_pairs=1)))

    def test_same_module(self):
        log = 'WaveStage grass ready proof=0\nWaveStage leaves ready proof=0\n'
        activation(log, 'wave')
        for bad in (log+'AlphaProof tag=15\n', log+'WaveStage fallback\n', log+'WaveBind reference=1\n',
                    log+'DualStage grass ready proof=0\n', log.replace('leaves','grass')):
            with self.assertRaises(ValueError):
                activation(bad,'wave')
        raw = 'WaveBind reference=1 key=1\nWaveBind reference=0 key=129\n'
        self.assertEqual(wave_bindings(raw*2,2), 2)
        for bad in (raw+raw, raw.replace('129','1'), raw.replace('=0','=1'), '', raw+'WaveBind invalid'):
            with self.assertRaises(ValueError):
                wave_bindings(bad,1)

    def test_blocks(self):
        def frames(phase):
            return b''.join(WORK.pack(11, 12, 1, ref, 1-ref, 0)
                            for ref in (phase == 1, phase == 2, phase == 2, phase == 1) for _ in range(2))
        for phase in (1,2):
            data = frames(phase)
            self.assertEqual(len(decode(data, phase, False, wave=True)), 8)
            for incorrect in (frames(3-phase), data[:-1], data.replace(WORK.pack(11,12,1,0,1,0),
                                                                         WORK.pack(11,12,1,0,0,0))):
                with self.assertRaises(ValueError):
                    decode(incorrect, phase, False, wave=True)

    def test_refuse_unknown_source(self):
        with self.assertRaises(ValueError):
            install({'VkDevice.h':'no known device signature'}, HERE)
