import argparse
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
from unittest.mock import patch

from prepare import CACHE, HEADER, placements, prepare, scenario


def snapshot(records):
    payload = b''.join(records)
    checksum = 2166136261
    for byte in payload:
        checksum = ((checksum ^ byte) * 16777619) & 0xffffffff
    return HEADER.pack(b'OGC1', len(records), 3721, len(payload) + HEADER.size, checksum) + payload


class Preparation(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.path = self.root / CACHE
        self.record = bytes(148) + struct.pack('<I4f', 1, 0, 0, 10, .25)
        self.args = argparse.Namespace(cell=[(-13, 21)], world='Tamriel', minimum=64, fade=7000,
                                       end=8000, runner=['runner.py'], dll=self.root / 'OBNG.dll',
                                       ini=self.root / 'OBNG.ini', output=self.root / 'result')

    def test_scenario(self):
        script = scenario('Tamriel', [(-13, 21), (0, 0)])
        self.assertIn('console-at area0 cow Tamriel -13 21', script)
        self.assertIn('console-at area1 cow Tamriel 0 0', script)
        self.assertTrue(script.endswith('wait 12\n'))
        for world, cells in [('Tamriel\nquit', [(0, 0)]), ('Test', []), ('Test', [(9999, 0)]),
                             ('Test', [(0, 0)] * 17)]:
            with self.assertRaises(ValueError):
                scenario(world, cells)

    def test_reader(self):
        good = snapshot([self.record])
        self.path.write_bytes(good)
        self.assertEqual(placements(self.path), (3721, {bytes(112): self.record[112:]}))
        for bad in [good[:-1], good[:-1] + b'x', snapshot([self.record] * 2), snapshot([bytes(152)]),
                    snapshot([self.record + b'x']), snapshot([self.record[:-1]]), snapshot([b'x'])]:
            self.path.write_bytes(bad)
            with self.assertRaises(ValueError):
                placements(self.path)

    def test_failed_or_empty_run(self):
        with patch('prepare.subprocess.run', side_effect=subprocess.CalledProcessError(1, 'slot')):
            with self.assertRaises(subprocess.CalledProcessError):
                prepare(self.args)
        with patch('prepare.subprocess.run'):
            with self.assertRaises(ValueError):
                prepare(self.args)
        self.assertFalse(self.args.output.exists())

    def test_slot_only(self):
        def runner(cmd, check):
            self.assertTrue(check)
            for item in ['--parallel', '--headless', '--exclusive', '--no-steamvr',
                         'OBNG.ini:Route:GrassChunkIndex=0', 'OBNG.ini:Route:GrassCache=1',
                         'OBNG.ini:Route:GrassCacheDisk=2', 'Grass:iMinGrassSize=64']:
                self.assertIn(item, cmd)
            target = Path(cmd[cmd.index('--data-from') + 1].split('=', 1)[1])
            (target / CACHE).write_bytes(snapshot([self.record]))

        with patch('prepare.subprocess.run', side_effect=runner) as run:
            prepare(self.args)
            self.assertEqual((self.args.output / CACHE).read_bytes(), snapshot([self.record]))
            with self.assertRaises(ValueError):
                prepare(self.args)
            self.assertEqual(run.call_count, 1)


if __name__ == '__main__':
    unittest.main()
