"""Synthetic windows and command-line checks for GPU list accounting."""
from pathlib import Path
import tempfile
import subprocess
import sys
import unittest

import gpu_passes as gp


def tick(i):
    return f'Log: summary at tick {i*10_000_000}'


def group(n, ms=4, lost=0, disjoint=0, target='800x600', entries=''):
    return [
        f'{gp.PREFIX}{n} frames read back ({lost} lost, {disjoint} disjoint), ms a frame: '
        f'from the first stamp to the last {ms:.3f}; actor shadows 1.0; image space 2.0; '
        f'by finish: #0 1.000 (0.0 lists, 1.0 records, target {target});',
        f'{gp.PREFIX}the largest pass lists, ms a frame (finish/pass id: class, records a frame):{entries}']


ENTRY = ' #0/405 3.000 (TallGrassShader, 32.0);'


class Lists(unittest.TestCase):
    def test_weighted(self):
        rows = [tick(0), tick(1), *group(90), tick(2),
                *group(1, 10, entries=ENTRY + ' #1/405 1.000 (TallGrassShader, 4.0);'),
                tick(3), *group(3, 2), tick(4), *group(80)]
        totals = gp.read_lists(rows, 10**7, 3 * 10**7)
        self.assertEqual((totals.windows, totals.ready, totals.elapsed), (2, 4, 16))
        key = ('405', 'TallGrassShader')
        self.assertEqual((totals.times[key], totals.records[key], totals.visible[key]), (4, 36, 1))
        self.assertEqual(totals.targets, {'800x600': 4})

    def test_missing(self):
        for rows in [[], [tick(0), tick(1), *group(1)[:-1]],
                     [tick(0), tick(1), *group(1), *group(1)],
                     [tick(0), tick(1), *group(1)[1:]], [tick(2), tick(1)],
                     [tick(0), tick(1), tick(2), *group(1)]]:
            with self.subTest(rows=rows), self.assertRaises(ValueError):
                gp.read_lists(rows, 0, 3 * 10**7)

    def test_broken_rows(self):
        for n, entries in [(1, ENTRY + ENTRY), (1, ENTRY[:-4]), (0, ENTRY)]:
            with self.subTest(entries=entries), self.assertRaises(ValueError):
                gp.read_lists([tick(0), tick(1), *group(n, entries=entries)], 0, 10**7)

    def run_cli(self, rows, args=(), nested=True):
        with tempfile.TemporaryDirectory() as where:
            run = Path(where)
            log = run / 'plugin-logs' if nested else run
            log.mkdir(exist_ok=True)
            (log / 'OBNG.log').write_text('\n'.join(rows))
            (run / 'OBVR.log').write_text('HandScript: mark a (x tick 0)\nHandScript: mark b (x tick 30000000)')
            return subprocess.run([sys.executable, '-B', Path(__file__).with_name('gpu-summaries.py'),
                                   run, '--from', 'a', '--to', 'b', *args],
                                  text=True, capture_output=True)

    def test_guard_and_legacy(self):
        rows = [tick(0), tick(1), *group(2, lost=1), tick(2), *group(3, entries=ENTRY)]
        out = self.run_cli(rows, ('--pass-lists', '--settle', '1'))
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertIn('3 ready  0 lost', out.stdout)
        self.assertIn('TallGrassShader', out.stdout)
        for nested in True, False:
            out = self.run_cli(rows, nested=nested)
            self.assertIn('5 frames read back', out.stdout)
        self.assertEqual(self.run_cli(rows, ('--pass-lists', '--settle', 'nan')).returncode, 2)

    def test_loss(self):
        for issue in [group(0, lost=3), group(9, disjoint=2),
                      group(1, target='1024x768'), group(4) + [gp.PREFIX+'7 list spans not kept']]:
            rows = [tick(0), tick(1), *group(2), tick(2), *issue]
            out = self.run_cli(rows, ('--pass-lists',))
            self.assertEqual(out.returncode, 2, out.stdout)
            self.assertIn('2 windows', out.stdout)


if __name__ == '__main__':
    unittest.main()
