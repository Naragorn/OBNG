import unittest
from unittest.mock import patch

from eye_work import ORDER, ROW, decode, summarize
from paired_run import native_run


class EyeWork(unittest.TestCase):
    def trace(self, edit=None):
        rows = [(0,36,0,0)]
        rows += [(i*1000000,i*500000,*kind) for i,kind in enumerate(ORDER*3,1)]
        if edit:
            edit(rows)
        return b''.join(ROW.pack(*r) for r in rows)

    @patch('eye_work.CAPACITY',37)
    def test_bounds_and_cpu(self):
        pairs = decode(self.trace())
        rows = list(summarize(pairs,13_000_000,24_000_000,1))
        self.assertIn(('world','both',1,5,5,10,10),rows)
        self.assertIn(('scene','right',1,.5,.5,1,1),rows)
        with self.assertRaises(ValueError):
            list(summarize(pairs,13_000_000,24_000_000,6))

    @patch('eye_work.CAPACITY',37)
    def test_invalid(self):
        for index,row in ((0,(0,35,0,0)),(2,(0,0,0,1)),(2,(2000000,1,0,1)),
                          (2,(2000000,1900000,0,1)),(9,(9000000,4500000,0,2))):
            with self.assertRaises(ValueError):
                decode(self.trace(lambda r:r.__setitem__(index,row)))
        for mode in ('eye-work','before-pixels'):
            with self.assertRaises(ValueError):
                native_run('unused',False,mode)
            with self.assertRaises(ValueError):
                native_run('unused',True,mode,fragment_probe=True)
