import itertools
from pathlib import Path
import runpy
import subprocess
import sys
import unittest


SCRIPT = Path(__file__).resolve().parents[1] / 'address-space.py'
TOOL = runpy.run_path(str(SCRIPT))
holes = TOOL['holes']
gap_stats = TOOL['gap_stats']


class AddressTest(unittest.TestCase):
    def test_all_small_layouts_and_bands(self):
        for bits in range(256):
            occupied = [i for i in range(8) if bits & (1 << i)]
            rows = [(i, i+1) for i in occupied]
            for lo, hi in itertools.combinations(range(9), 2):
                free = [i for i in range(lo, hi) if i not in occupied]
                expected = []
                for _, entries in itertools.groupby(enumerate(free), key=lambda x: x[1] - x[0]):
                    group = list(entries)
                    expected.append((len(group), group[0][1]))
                self.assertEqual(holes(rows, lo, hi), sorted(expected, reverse=True))

    def test_cutoffs_and_pressure(self):
        self.assertEqual(gap_stats(holes([(0, 2**32)])), (0, 0, None))
        self.assertEqual(gap_stats(holes([(0, 0x8000), (0x30000, 2**33)])),
                         (0x20000, 0x20000, 0x10000))
        self.assertEqual(holes([(1, 2), (7, 9)], 3, 5), [(2, 3)])
        for rows in ([(-1, 1)], [(1, 1)], [(1, 4), (3, 5)], [(10, 11), (4, 8)]):
            with self.assertRaises(ValueError):
                holes(rows)
        for a, b in ((-1, 8), (3, 3), (2, 1), (2, 2**32+1)):
            with self.assertRaises(ValueError):
                holes([], a, b)

    def test_offline(self):
        header = "mark,tick,end,pid,start,stop,access,kind,resident_KiB,anon_KiB,private_dirty_KiB\n"
        rows = ("market,11,12,100,0x10000,0x7ff00000,---p,anon,0,0,0\n"
                "market,11,12,100,0x80200000,0x100000000,rw-p,file,12,5,0\n"
                "repeat1,17,18,100,0x0,0x100001000,rw-p,anon,30,30,30\n")

        def read(data, *args):
            return subprocess.run([sys.executable, "-B", str(SCRIPT), "--segments", *args],
                                  input=header+data, text=True, capture_output=True)
        result = read(rows)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.splitlines()[1].split(),
                         ['market', '1.000', '1.000', '0x7FF00000', '2.000', '2.000', '0x80000000',
                          '3.000', '3.000', '0x7FF00000'])
        self.assertEqual(result.stdout.splitlines()[2].split(), ['repeat1'] + ['0.000', '0.000', '-'] * 3)
        for bad in (read(rows + rows), read(rows, '2'), read(rows, '--blocks'), read(rows, '--top', '25'), read('')):
            self.assertEqual(bad.returncode, 2)
