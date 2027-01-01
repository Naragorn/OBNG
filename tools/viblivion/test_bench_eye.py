from io import BytesIO
import unittest

from eye_report import ORDER, split
from scene_report import ROW, intervals


class Eye(unittest.TestCase):
    def test_order_and_totals(self):
        rows = list(enumerate(ORDER * 2, 1))
        data = ROW.pack(len(rows),0,0,0) + b''.join(ROW.pack(7,ms,k+1,0) for ms,k in rows)
        seen = []
        times = intervals(BytesIO(data), lambda i,k,ms: seen.append((k,ms)))
        result = split(seen, True)
        self.assertEqual(result['left','grass'], 6)
        self.assertEqual(result['right','grass'], 16)
        self.assertEqual(times[7][405], 22)
        self.assertEqual(split(seen[:5],False)['desktop','leaves'], 1)
        for bad in (seen[:5], seen[1:], seen+[seen[-1]], seen[::-1], seen[:2]+seen[3:]):
            with self.assertRaises(ValueError):
                split(bad, True)
        with self.assertRaises(ValueError):
            split(seen, False)
