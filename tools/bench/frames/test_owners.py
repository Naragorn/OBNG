import io
import unittest
from contextlib import redirect_stdout
from dataclasses import replace

import owners
from roots import Root

TRACE = """actor FF000BD2
scan 9 0 0
1 10 0040F000 3 1 4
scan 11 1 2
2 15 004E1372 3 -1 3
scan 20 2 2
"""
MODEL = Root(0xFF000BD2, 8, 16, 3, 0)


class OwnerTest(unittest.TestCase):
    def test_scans_and_match(self):
        actor, end, events = owners.parse(io.StringIO(TRACE))
        self.assertEqual((actor, end), (MODEL.form, 20))
        self.assertEqual(owners.match(MODEL, end, events), 1)
        result = io.StringIO()
        with redirect_stdout(result):
            owners.report(events, 1, 1)
        self.assertIn('inferred start 3 last 3 net 0 counter gaps 0 sum 0', result.getvalue())

    def test_integrity(self):
        for bad in ('', TRACE[:-4], TRACE.replace('FF000BD2', '00000000'),
                    TRACE.replace('1 10', '2 10'), TRACE.replace('11 1 2', '9 1 2'),
                    TRACE.replace('20 2 2', '20 2 3'), TRACE.replace('11 1 2', '11 1 3'),
                    TRACE.replace('11 1 2', '11 0 2'), TRACE.replace('3 -1', '3 0')):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                owners.parse(io.StringIO(bad))

    def test_association(self):
        _, end, events = owners.parse(io.StringIO(TRACE))
        for model in (replace(MODEL, created=0), replace(MODEL, created=11), replace(MODEL, drop=14),
                      replace(MODEL, remaining=2), replace(MODEL, drop=21)):
            with self.subTest(model=model), self.assertRaises(ValueError):
                owners.match(model, end, events)
        for group in (events[:1], events * 2, [events[0], replace(events[1], delta=1)]):
            with self.assertRaises(ValueError):
                owners.match(MODEL, end, group)
