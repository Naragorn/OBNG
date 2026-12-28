import unittest

import stereo as s


def event(kind, pid, a, b, step=0, eye=2, vr=0):
    return dict(present_id=str(pid), event_type=kind, pass_index=str(step), eye=str(eye),
                status='0', start_tick=str(a), end_tick=str(b), vr_frame_id=str(vr))


def stereo(single=False):
    cpu = [event('poses_wait', 8, 94, 100, vr=9), event(s.PASS, 8, 101, 105),
           event(s.COPY, 8, 105, 106, 0, 0)]
    if not single:
        cpu.append(event(s.PASS, 8, 107, 111, 1))
    cpu.extend([event(s.COPY, 8, 111, 112, 1, 1), event('present', 9, 113, 115),
                event('poses_wait', 9, 118, 120, vr=10)])
    frame = dict(event('frame', 9, 113, 115, vr=9), delivered_mode='world_dual')
    gpu = [dict(r, status='ready', frequency='2000') for r in cpu if r['event_type'] in (s.PASS, s.COPY)]
    for q in gpu:
        if q['event_type'] == s.COPY:
            q.update(vr_frame_id='9', pass_index='0')
    return cpu, [frame], gpu


class StereoTest(unittest.TestCase):
    def measure(self, rows, lo=100, hi=120):
        return s.analyze(*rows, 1000, lo, hi)

    def test_orders_and_present_offset(self):
        for single in (True, False):
            cpu, frames, gpu = stereo(single)
            count, totals = self.measure((cpu[::-1], frames, gpu[::-1]))
            self.assertEqual(count, 1 if single else 2)
            self.assertEqual(totals['interval'], [20])
            self.assertEqual(totals['work'], [18])
            self.assertEqual(totals['through_present'], [15])
            self.assertEqual(totals['after_present'], [3])
            self.assertEqual(totals['scene_pass.cpu'], [count*4])
            self.assertEqual(totals['scene_pass.gpu'], [count*2])
            self.assertEqual(totals['eye_capture.gpu'], [1])
            self.assertEqual(totals['eye_capture.1.gpu'], [.5])

    def test_bad_ids_and_failures(self):
        for group, i, key, wrong in [
                (0, 0, 'present_id', '6'), (0, 1, 'pass_index', '1'),
                (0, 1, 'status', '1'), (0, 2, 'eye', '1'), (0, 2, 'start_tick', '104'),
                (0, -2, 'present_id', '8'), (0, -2, 'end_tick', '119'),
                (1, 0, 'delivered_mode', 'live_menu'), (1, 0, 'status', '1'),
                (1, 0, 'vr_frame_id', '8'), (2, 0, 'status', 'pending_at_stop'),
                (2, 1, 'status', 'error'), (2, 1, 'vr_frame_id', '10'),
                (2, -1, 'frequency', '0'), (2, -1, 'frequency', '1000'),
                (2, 0, 'frequency', '0'), (2, 0, 'end_tick', '90'), (2, 0, 'end_tick', '106')]:
            rows = stereo()
            rows[group][i][key] = wrong
            with self.subTest(case=(group, i, key, wrong)), self.assertRaises(ValueError):
                self.measure(rows)

    def test_missing_and_duplicate(self):
        for group, row in ((0, 0), (0, 2), (0, 3), (0, -2), (1, 0), (2, 0), (2, -1)):
            for duplicate in (True, False):
                rows = stereo()
                if duplicate:
                    rows[group].append(rows[group][row])
                else:
                    rows[group].pop(row)
                with self.subTest(case=(group, row, duplicate)), self.assertRaises(ValueError):
                    self.measure(rows)

    def test_partial_beats(self):
        for lo, hi in ((99, 120), (100, 121), (101, 120), (100, 119)):
            with self.assertRaises(ValueError):
                self.measure(stereo(), lo, hi)

    def test_window(self):
        log = 'HandScript: mark a (tick 100)\nHandScript: mark b (tick 300)\n'
        meta = dict(qpc_frequency=10, start_tick=120, end_tick=250)
        self.assertEqual(s.bounds(meta, log, 'a:b', 3, 10), (130, 230))
        for skip, duration in ((1, 10), (2, 0), (3, 19), (3, 13), (3, None), (3, float('nan'))):
            with self.assertRaises(ValueError):
                s.bounds(meta, log, 'a:b', skip, duration)
        for extra in (log, 'HandScript: mark c (tick 160)'):
            with self.assertRaises(ValueError):
                s.bounds(meta, log+extra, 'a:b', 3, 10)

    def test_harness(self):
        summary = '# stereo - PASS\n- exclusive (asked)\n- stand-in headset: sim - 121x120 an eye, 72.5 Hz, IPD 63 mm'
        log = 'HandScript: finished'
        self.assertEqual(s.headset(summary, log)[1], 72.5)
        for word in ('PASS', 'exclusive', 'IPD'):
            with self.assertRaises(ValueError):
                s.headset(summary.replace(word, '?'), log)
        with self.assertRaises(ValueError):
            s.headset(summary, log+'\nHandScript: WARNING')

    def test_nearest_rank(self):
        text = s.stats(list(range(1, 101)), 50)
        self.assertIn('p95 95.000 p99 99.000 worst 100.000 over 80', text)
