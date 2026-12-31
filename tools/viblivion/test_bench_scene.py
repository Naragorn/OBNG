"""The detailed intervals must preserve the profiler's complete scene total."""
import io
import unittest

from scene_overlay import compact
from scene_report import CAPACITY, ROW, intervals, summarize


def trace(*rows):
    return io.BytesIO(ROW.pack(len(rows), 0, 0, 0) + b''.join(ROW.pack(*row) for row in rows))


class Scene(unittest.TestCase):
    def test_alignment_and_inactive_frames(self):
        times = intervals(trace((5, 1., 406, 0), (4, 3.00049, 0, 0), (5, 2., 406, 0),
                                (5, .5, 419, 0)))
        totals = {4: {'gpu_scene': '3.000'}, 5: {'gpu_scene': '3.500'}}
        scene, other, grass, tail = summarize(times, [4, 5], totals)
        self.assertEqual(scene[:3], ('scene', 2, 2))
        self.assertEqual(other[:3], (-1, 2, 1))
        self.assertEqual(grass[:5], (405, 2, 1, 1.5, 3.))
        self.assertEqual(tail[0], 418)
        self.assertAlmostEqual(other[-1]+grass[-1]+tail[-1], 100.)

    def test_compact_only_inside_scope(self):
        block = 'void run()\n{\n    if (ok)\n    {\n    }\n    while (more)\n    {\n    }\n}'
        text = block.replace('run', 'skip')+'\n'+block
        result = compact(text, 'void run(')
        self.assertEqual(result.split(), text.split())
        self.assertEqual(result.count('\n'), text.count('\n')-2)
        self.assertTrue(result.startswith(block.replace('run', 'skip')))
        with self.assertRaises(ValueError):
            compact(result, 'void run(')

    def test_bad_trace(self):
        cases = [io.BytesIO(ROW.pack(n, 0, 0, flag)) for n, flag in
                 ((1, 1), (CAPACITY, 0), (1, 0), (0, 0))]
        cases.extend([io.BytesIO(b''), trace((1, -1., 1, 0)), trace((1, float('nan'), 1, 0)),
                      trace((1, 1., 420, 0)), trace((1, 1., 1, 1)), trace((0, 1., 1, 0))])
        for stream in cases:
            with self.assertRaises(ValueError):
                intervals(stream)

    def test_unmatched_totals(self):
        times = intervals(trace((1, 1., 2, 0)))
        for ids, total in (([1], 1.001), ([1], float('nan')), ([1, 1], 1.), ([2], 1.), ([], 1.)):
            with self.assertRaises(ValueError):
                list(summarize(times, ids, {1: {'gpu_scene': total}}))
        with self.assertRaises(ValueError):
            list(summarize(times, [1], {}))
