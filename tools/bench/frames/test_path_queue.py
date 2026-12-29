from contextlib import redirect_stdout
import io
import unittest

import path_queue as pq


def fixture():
    rows = ['enabled at 100 ticks per second']
    for i in [1, 2]:
        rows.extend([
            f'{i}00..{i+1}00 requests 2 immediate 1 ignored 0 repeatWaiting 1 repeatSuccess 0 repeatFailure 0 changed 0',
            'pending 1 success 1 failure 0 cancelled 0 unmatched 0 lost 0',
            f'samples 2 sumHigh 1 sumRegular 1 maxDepth {i} inFlight 1 idleWithQueue 1',
            'request 2 calls 3 ticks max 2', 'check 2 calls 2 ticks max 1',
            'remove 0 calls 0 ticks max 0', 'update 2 calls 4 ticks max 2',
            'inline 0 calls 0 ticks max 0', 'toSuccess 1 calls 45 ticks max 45',
            'toFailure 0 calls 0 ticks max 0',
            f'offThreadTotals {i} builds {i*7} ticks max 7 other 0',
        ])
    return [pq.PREFIX + row for row in rows]


class QueueTest(unittest.TestCase):
    def test_select_whole_and_subtract_prior_worker(self):
        windows = list(pq.parse(fixture(), 100))
        output = io.StringIO()
        with redirect_stdout(output):
            pq.report(windows, 101, 300, 100)
        self.assertIn('1 complete window(s), 1.000s', output.getvalue())
        self.assertIn('off-thread builds 1 total 70.000 ms', output.getvalue())
        self.assertIn('toSuccess 1 total 450.000 ms mean 450.0000 max 450.0000', output.getvalue())
        with self.assertRaises(ValueError):
            pq.report(windows, 101, 299, 100)

    def test_maximum_not_sum(self):
        output = io.StringIO()
        with redirect_stdout(output):
            pq.report(list(pq.parse(fixture(), 100)), 100, 300, 100)
        self.assertIn('maxDepth 2', output.getvalue())
        self.assertIn('off-thread builds 2 total 140.000 ms', output.getvalue())

    def test_declines(self):
        for old, new in (('100 ticks per', '99 ticks per'), ('200..300', '201..300'),
                         ('maxDepth 2', 'maxDepth 0'), ('requests 2', 'requests 3'),
                         ('success 1', 'success 0'), ('request 2 calls', 'request 0 calls'),
                         ('cancelled', 'missing'), ('2 builds 14', '0 builds 0'),
                         ('max 45', 'max 46'), ('ticks max', 'bad'), ('pending 1', 'pending -1')):
            with self.subTest(old=old), self.assertRaises(ValueError):
                list(pq.parse([v.replace(old, new) for v in fixture()], 100))
        with self.assertRaises(ValueError):
            list(pq.parse(fixture()[:-1], 100))


if __name__ == '__main__':
    unittest.main()
