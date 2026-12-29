import unittest

import frames
import geometry
import matched
from test_matched import trace


def fight(step=100, rate=1000):
    hz, rows, marks, size = trace(step, rate)
    return hz, [r._replace(targeting=50, objects=100, triangles=20000,
                           batches=300, pass_triangles=60000) for r in rows], marks, size


class GeometryTest(unittest.TestCase):
    def test_format_and_stride(self):
        rows = [r._replace(triangles=0xffffffff) for r in fight()[1][2:7]]
        payload = b''.join(frames.SCENE_ROW.pack(*r) for r in rows)
        def pack(tag, stride, count=3):
            return frames.HEADER.pack(tag, stride, 5, 1000, count, 0) + payload
        self.assertEqual(frames.decode(pack(b'OBNGFR02', 48)), (1000, rows[:3]))
        for data in (pack(b'OBNGFR02', 32), pack(b'OBNGFR01', 48), pack(b'OBNGFR02', 48, 6),
                     pack(b'OBNGFR02', 48)[:-1], pack(b'OBNGFR03', 48)):
            with self.assertRaises(ValueError):
                frames.decode(data)

    def test_attribution_and_strict_trace_pairs(self):
        a, b = fight(), fight(50, 1200)
        # 3000 brackets the first second, 4000 ends its final interval.
        a[1][31] = a[1][31]._replace(objects=1)
        a[1][41] = a[1][41]._replace(batches=500)
        total, groups, kept, good = geometry.select(a, b, 50, 5)
        self.assertEqual((total, groups['combat'], len(good)), (8, 8, 7))
        self.assertNotIn(('return50', 3), good)
        self.assertIn(('return50', 4), good)
        self.assertEqual([len(s) for s in kept['similar']], [70, 168])
        self.assertEqual(geometry.means(kept['similar'][0]), (100, 20000, 300, 60000))
        self.assertEqual(geometry.means(kept['combat'][0]), (100, 20000, 302.5, 60000))
        a[1][41] = a[1][41]._replace(targeting=49)
        self.assertEqual(geometry.select(a, b, 50, 5)[1]['combat'], 6)
        for key in ('objects', 'triangles', 'batches', 'pass_triangles'):
            changed = fight()
            changed[1][38] = changed[1][38]._replace(**{key: 999999})
            self.assertEqual(geometry.select(changed, b, 50, 5)[1]['similar'], 7)

    def test_smaller_denominator_and_refusal(self):
        for x, y in ((100, 105), (105, 100)):
            self.assertTrue(geometry.comparable([x], [y], 5))
            self.assertFalse(geometry.comparable([x], [y], 4.99))
        self.assertFalse(geometry.comparable([0], [0], 5))
        for tolerance in (-1, float('nan'), float('inf'), 101):
            with self.assertRaises(ValueError):
                geometry.comparable([2], [2], tolerance)
        with self.assertRaises(ValueError):
            geometry.means([])
        old = trace()
        old[1][:] = [r._replace(targeting=50) for r in old[1]]
        with self.assertRaises(ValueError):
            geometry.select(old, fight(), 50, 5)
        with self.assertRaises(ValueError):
            matched.select(old, fight())
        with self.assertRaises(ValueError):
            matched.four_runs([old, old, fight(), old], 50)
        self.assertFalse(geometry.select(fight(), fight(), 64, 5)[3])
