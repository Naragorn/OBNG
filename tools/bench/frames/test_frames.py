import contextlib
import io
import unittest

from frames import HEADER, ROW, Frame, check_run, decode, screen, select, summarize


def packed(rows, *, count=None, invalid=0, magic=b'OBNGFR01', rate=1000, stride=ROW.size):
    n = len(rows)
    return (HEADER.pack(magic, stride, n, rate, count if count is not None else n, invalid) +
            b''.join(ROW.pack(*r[:6]) for r in rows))


def frames():
    return [Frame(i * 10 + 5, i * 10 + 10, 47, 50, 0) for i in range(10)]


class TraceTest(unittest.TestCase):
    def test_partial_capacity(self):
        rows = frames()
        self.assertEqual(decode(packed(rows, count=3)), (1000, rows[:3]))

    def test_invalid_inputs(self):
        rows = frames()
        bad = [b'', packed(rows)[:-1], packed(rows) + b'\0', packed(rows, invalid=1),
               packed(rows, count=1), packed(rows, count=11), packed(rows, rate=0),
               packed(rows, stride=28), packed(rows, magic=b'OBNGFR02')]
        for changes in (dict(begin=19), dict(end=25), dict(menu=2), dict(reserved=3),
                        dict(active=-1), dict(targeting=-1)):
            altered = rows.copy()
            altered[2] = altered[2]._replace(**changes)
            bad.append(packed(altered))
        for blob in bad:
            with self.assertRaises(ValueError):
                decode(blob)

    def test_filters_cover_whole_interval(self):
        marks = {'a': 10, 'b': 100, 'photo': 45}
        rows = frames()
        count, kept = select(rows, marks, 'a', 'b', 15, None)
        self.assertEqual(count, 5)
        self.assertEqual([b.end for a, b in kept], [40, 70, 80, 90, 100])
        rows[7] = rows[7]._replace(active=49)
        rows[2] = rows[2]._replace(menu=1)
        count, kept = select(rows, marks, 'a', 'b', 0, 50)
        self.assertEqual(count, 7)
        self.assertEqual([b.end for a, b in kept], [20, 50, 60, 70, 100])
        stats = summarize(kept, 1000, 100)
        self.assertEqual((stats['fps'], stats['over'], stats['outside'], stats['swap']), (100, 0, 5, 5))
        self.assertEqual(stats['targeting'], '47..47')
        self.assertEqual(summarize(kept, 1000, 120)['over'], 5)

    def test_whole_window_and_marks(self):
        marks = {'a': 10, 'b': 100, 'c': 101, 'd': 8}
        for start, end in [('a', 'c'), ('d', 'a'), ('a', 'e'), ('b', 'a')]:
            with self.assertRaises(ValueError):
                select(frames(), marks, start, end, 0, None)
        with self.assertRaises(ValueError):
            summarize([], 1000, 60)

    def test_fps_is_not_mean_of_instantaneous_rates(self):
        a, b, c = frames()[:3]
        c = c._replace(begin=40, end=50)
        stats = summarize([(a, b), (b, c)], 1000, 60)
        self.assertEqual((stats['fps'], stats['mean'], stats['p95'], stats['worst']), (50, 20, 30, 30))
        self.assertEqual((stats['swap'], stats['outside'], stats['over']), (7.5, 12.5, 1))

    def test_actual_size_overrides_game_request(self):
        log = ('Config: Render.Enabled=0 GameFrame=1 Stereo=none EyeSeparationScale=1.00\n'
               'Resolution: the game asked for 1280x800 fullscreen, and is getting 1536x1536 windowed\n'
               'Render: back buffer image=0000000011AA1100 1536x1536 format=44 samples=1 layout=1\n')
        self.assertEqual(screen(log, None), '1536x1536')
        self.assertEqual(screen(log + log, '1536x1536'), '1536x1536')
        for bad, size in [(log, '1280x800'), (log.replace('Enabled=0', 'Enabled=1'), None),
                          (log.replace('Stereo=none', 'Stereo=dual'), None),
                          (log.split('Render: back buffer')[0], None),
                          (log + log.replace('1536x1536', '1280x800'), None)]:
            with self.assertRaises(ValueError):
                screen(bad, size)

    def test_no_other_harness_failure_accepted(self):
        missing = ("# test - FAIL\n\nProblems:\n- the stand-in's headset is not the one asked for - "
                   'missing in the log: "two 1536x1536 eye textures ready", "display runs at 72.00 Hz", '
                   '"IPD 63.0 mm"\n\nNotes:\n- exclusive (asked for)\n')
        script, log = 'ini Render Enabled=0\n', 'HandScript: finished\n'
        with contextlib.redirect_stderr(io.StringIO()) as out:
            check_run(missing, script, log, True)
        self.assertIn('FAIL', out.getvalue())
        check_run('# x - PASS\nNotes:\n- exclusive', script, log, False)
        for args in [(missing, script, log, False), (missing, script, '', True),
                     (missing, script, log + 'HandScript: WARNING', True),
                     (missing, 'ini Render Enabled=1', log, True),
                     (missing.replace('exclusive', 'parallel'), script, log, True),
                     (missing.replace('Notes:', '- interrupted\n\nNotes:'), script, log, True)]:
            with self.assertRaises(ValueError):
                check_run(*args)


if __name__ == '__main__':
    unittest.main()
