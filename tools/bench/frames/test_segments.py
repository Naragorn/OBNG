import csv
import io
from pathlib import Path
import tempfile
import unittest

import segments

SAMPLE = """01000-02000 rw-p 00000000 00:00 0
Size: 4 kB
Rss: 4 kB
Anonymous: 4 kB
Private_Dirty: 0 kB
400000-500000 r-xp 00000000 80:04 3 /tmp/name with spaces
Rss: 748 kB
Anonymous: 8 kB
Private_Dirty: 12 kB
"""


class SegmentTest(unittest.TestCase):
    def test_regions(self):
        rows = list(segments.mappings(SAMPLE))
        self.assertEqual(rows[0], ('0x1000', '0x2000', 'rw-p', 'anon', 4, 4, 0))
        self.assertEqual(rows[1], ('0x400000', '0x500000', 'r-xp', 'file', 748, 8, 12))
        self.assertEqual(segments.kind('[heap]'), 'heap')
        self.assertEqual(segments.kind('[anon:wine]'), 'anon')
        self.assertEqual(segments.kind('/dev/zero (deleted)'), 'shared')
        self.assertEqual(segments.kind('/dev/dri/renderD128'), 'device')
        for s in ('', SAMPLE.replace('748', '7'), SAMPLE.replace('Anonymous', 'Rss'),
                  SAMPLE.replace('01000-', '02000-'), SAMPLE + SAMPLE, SAMPLE.rsplit('Private', 1)[0]):
            with self.assertRaises(ValueError):
                list(segments.mappings(s))

    def test_partial_and_superseded(self):
        with tempfile.TemporaryDirectory() as folder:
            out = io.StringIO()
            task = segments.Snapshots(out)
            p = Path(folder)
            log = p / 'OBVR.log'
            (p / 'smaps').write_text(SAMPLE)
            self.assertIsNone(task.update(log, 0))
            line = 'HandScript: mark repeat1 (t=5.0 s, line 1, scene call 0, tick 100)\r\n'
            log.write_text(line[:-2])
            self.assertIsNone(task.update(log, 90000000))
            log.write_text(line)
            self.assertIsNone(task.update(log, 80000099))
            task.capture(p, p, 90000000)
            self.assertNotIn('/tmp/name', out.getvalue())
            self.assertEqual([r['mark'] for r in csv.DictReader(io.StringIO(out.getvalue()))], ['repeat1'] * 2)
            self.assertIsNone(task.update(log, 100000000))
            log.write_text(line + line.replace('repeat1', 'woods') + line.replace('repeat1', 'end'))
            self.assertIsNone(task.update(log, 100000001))
            with log.open('a') as f:
                f.write(line)
            with self.assertRaises(ValueError):
                task.update(log, 100000002)
            with log.open('a') as f:
                f.write(line.replace('repeat1', 'repeat2'))
            with self.assertRaises(ValueError):
                task.update(log, 150000000)

    def test_split(self):
        def add(mark, tick, lo, hi, anon, pid=42):
            writer.writerow([mark, tick, tick+1, pid, hex(lo), hex(hi), 'rw-p', 'anon', 10, anon, 4])
        data = io.StringIO()
        writer = csv.writer(data)
        writer.writerow(segments.HEADER)
        limit = 1 << 32
        add('market', 50, 0, limit, 10)
        add('market', 50, limit, limit+100, 8)
        add('repeat1', 60, limit-32, limit+64, 6)
        rows = segments.report(io.StringIO(data.getvalue()))
        self.assertEqual(rows['market'], [50, 51, 20, 10, 8, 0])
        self.assertEqual(rows['repeat1'], [60, 61, 10, 0, 0, 6])
        good = data.getvalue()
        for bad in ['', good.replace('60,61,42', '60,61,41'),
                    good.replace('repeat1,60,61', 'repeat1,50,51'), good + good]:
            with self.assertRaises(ValueError):
                segments.report(io.StringIO(bad))
