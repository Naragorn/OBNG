from dataclasses import replace
import io
import unittest

import heap_sites as hs

TRACE = """begin 10 14 4096 8192 32 48 123 7 0 2 0 5 88
00402110 1 32
00401234 4 56
end
"""


class SiteTest(unittest.TestCase):
    def parse(self, text):
        return hs.parse(io.StringIO(text))

    def test_different_key_domains(self):
        scoped = 'actor-scopes\n' + TRACE
        with self.assertRaises(ValueError):
            self.parse(scoped)
        with self.assertRaises(ValueError):
            hs.parse(io.StringIO(TRACE), actors=True)
        self.assertEqual(len(hs.parse(io.StringIO(scoped), actors=True)), 1)

    def test_focus(self):
        sites = 'focus-sites FF000BD2\n' + TRACE
        self.assertEqual(len(hs.parse(io.StringIO(sites), focus='FF000BD2')), 1)
        for key in ('FF000BD1', None, '00000000', 'FFFFFFFF', 'FF000BD2 ', '1'):
            with self.subTest(key=key), self.assertRaises(ValueError):
                hs.parse(io.StringIO(sites), focus=key)
        with self.assertRaises(ValueError):
            hs.parse(io.StringIO(sites), actors=True, focus='FF000BD2')
        with self.assertRaises(ValueError):
            hs.parse(io.StringIO(TRACE), focus='FF000BD2')

    def test_summary(self):
        item, = self.parse(TRACE)
        self.assertEqual(item.tick, 12)
        self.assertEqual(item.unmatched, 2)
        b = replace(item, sites={'00401234': (6, 43), '00405555': (1, 200)})
        self.assertEqual(hs.changes([item, b], 0)[0], (2, '00401234', [4, 6]))
        self.assertEqual(hs.changes([item, b], 1)[0], (200, '00405555', [0, 200]))

    def test_malformed(self):
        for bad in ('', TRACE * 2, TRACE[:-4], 'disabled\n', TRACE.replace('5 88', '5 89'),
                    TRACE.replace('0 2 0', '1 2 0'), TRACE.replace('0 2 0', '0 2 1'),
                    TRACE.replace('00401234', '00402110'), TRACE.replace('8192', '16')):
            with self.assertRaises(ValueError):
                self.parse(bad)

    def test_visits(self):
        names = ['ready', 'first', 'market', *hs.returns.MOVES, 'done']
        marks = {s: 20 * i for i, s in enumerate(names)}
        item, = self.parse(TRACE)
        samples = [replace(item, begin=t+8, end=t+10) for t in (40, 100, 160)]
        self.assertEqual(list(hs.visits(samples, marks, 1)), ['market', 'woods', 'repeat'])
        for bad in (samples[1:], samples[:2] + [replace(samples[2], base=10)]):
            with self.assertRaises(ValueError):
                hs.visits(bad, marks, 1)
