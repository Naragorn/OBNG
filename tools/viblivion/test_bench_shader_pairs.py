"""The worker selection and trace shape must match the order of the four-Present trial."""
from collections import Counter
import unittest

from paired_plan import preset
from shader_pair_report import WORK, blocks, decode, details, reference, stable, summarize_window, whole_gpu
from vegetation_checks import pair_ini


def trace(phase, fog):
    rows = bytearray()
    for i in range(1, 9):
        old = int(reference(i, phase))
        for tag in (405, 14):
            rows.extend(WORK.pack(tag, 20, 1, old, int(fog and not old), 0))
    return rows


class ShaderPair(unittest.TestCase):
    def test_input(self):
        for choice in ('early', 'fog'):
            base = dict(engine='native', profile=True, options='RenderThread=1', shader_pairs=1, **{choice: choice})
            source = preset(b'', True, True, profile=True, **{choice: choice})
            for phase in (1, 2):
                out = pair_ini(source, dict(base, shader_pairs=phase))
                self.assertEqual(out.replace(f'iBenchVegetationPairs={phase}\r\n'.encode(), b''), source)
            for change in (dict(profile=False), dict(fragment_probe=True), dict(geometry='grass'), dict(engine='classic'),
                           dict(early='early', fog='fog'), dict(shader_pairs=3), dict(alpha='alpha'), dict(release=True)):
                with self.assertRaises(ValueError):
                    pair_ini(source, base | change)

    def test_order_and_truncation(self):
        for phase in (1, 2):
            data = trace(phase, True)
            self.assertEqual(len(decode(data, phase, True)), 16)
            for bad, mode, fog in [(data,3-phase,True), (data,phase,False), (data[:-1],phase,True),
                                   (b'',phase,True), (data[:32],phase,True)]:
                with self.assertRaises(ValueError):
                    decode(bad, mode, fog)
            for row in [(1,0,1,1,0,0), (1,1,0,0,0,0), (0,0,0,0,0,1), (0,0,0,0,1,0)]:
                with self.assertRaises(ValueError):
                    decode(WORK.pack(*row)*2, phase, True)
        self.assertEqual([reference(i,1) for i in range(1,5)], [True,False,False,True])
        self.assertEqual([reference(i,2) for i in range(1,5)], [False,True,True,False])

    def test_blocks(self):
        groups = blocks(list(range(3,14)))
        self.assertEqual(groups, [range(5,9),range(9,13)])
        for ids in ([], [1,2,4,5], [2,3,4,5]):
            with self.assertRaises(ValueError):
                blocks(ids)
        samples = {i: (3 if reference(i,1) else 1) for i in range(5,13)}
        row = details(groups, 1, samples)
        self.assertEqual((row[0], float(row[5]), row[-1]), (2,-2,2))
        self.assertEqual((float(details(groups, 2, samples)[5]), details(groups,2,samples)[-1]), (2,0))
        self.assertEqual(len(details([],1,samples)),len(row))

    def test_total_requires_both_passes(self):
        ids = list(range(1,9))
        work = decode(trace(1, False), 1, False)
        gpu = {i: dict(gpu_ms=2, pipelines_created=0, shaders_compiled=0, readbacks=0, ring_overflows=0)
               for i in ids}
        work[2,14] = (42,20,1,0)
        self.assertEqual([r[4] for r in whole_gpu(ids,work,gpu,1)], [2,1])
        work[6,405] = (42,20,1,0)
        self.assertEqual([r[4] for r in whole_gpu(ids,work,gpu,1)], [2,0])
        gpu[1]['gpu_ms'] = float('nan')
        with self.assertRaises(ValueError):
            list(whole_gpu(ids,work,gpu,1))

    def test_match(self):
        ids = list(range(1,9))
        work = decode(trace(1, True), 1, True)
        times = {i: Counter({405:1.75,14:2.25}) for i in ids}
        gpu = {i: dict(gpu_scene=4, pipelines_created=0, shaders_compiled=0, readbacks=0, ring_overflows=0)
               for i in ids}
        work[2,14] = (42,20,1,1)
        self.assertTrue(stable(ids[:4],work,gpu,405))
        self.assertFalse(stable(ids[:4],work,gpu,14))
        gpu[6]['readbacks'] = 1
        rows = list(summarize_window(ids,work,times,gpu,1,True))
        self.assertEqual([r[4] for r in rows], [2,1,2,0])
        gpu[6]['gpu_scene'] = 5
        with self.assertRaises(ValueError):
            list(summarize_window(ids,work,times,gpu,1,True))
