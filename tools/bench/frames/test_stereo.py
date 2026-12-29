import json
from pathlib import Path
import tempfile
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

    def test_explicit_cpu_only_still_checks_order_and_both_eyes(self):
        for single in (True, False):
            cpu, frames, gpu = stereo(single)
            count, data = self.measure((cpu, frames, None))
            self.assertEqual(count, 1 if single else 2)
            self.assertFalse(any(key.endswith('.gpu') for key in data))
            timed = self.measure((cpu, frames, gpu))[1]
            self.assertEqual(dict(data), {k: v for k, v in timed.items() if not k.endswith('.gpu')})
            with self.assertRaises(ValueError):
                self.measure((cpu, frames, []))
            for bad in (cpu[:2]+cpu[3:], cpu[:-1], cpu+[cpu[1]]):
                with self.assertRaises(ValueError):
                    self.measure((bad, frames, None))

    def test_profiler_mode_is_never_an_implicit_fallback(self):
        with tempfile.TemporaryDirectory() as root:
            run = Path(root)
            capture = run / 'OBVR-performance-1'
            capture.mkdir()
            meta = dict(status='complete', truncated_capacity=False, schema_version=1,
                        mode='window', frame_count=1, event_count=1, gpu_count=0, gpu_timing=False)
            manifest = capture/'manifest.json'
            manifest.write_text(json.dumps(meta))
            for name in ('cpu_events.csv', 'frames.csv'):
                (capture/name).write_text('status\n0\n')
            samples = capture/'gpu_samples.csv'
            samples.write_text('status\n')
            self.assertIsNone(s.read_capture(run, cpu_only=True)[3])
            with self.assertRaisesRegex(ValueError, 'mode disagrees'):
                s.read_capture(run)
            samples.write_text('status\nready\n')
            for update in (dict(gpu_count=1), dict(gpu_timing=True), dict(gpu_timing=None), {}):
                manifest.write_text(json.dumps(dict(meta, **update)))
                with self.assertRaises(ValueError):
                    s.read_capture(run, cpu_only=True)
            meta.update(gpu_timing=True, gpu_count=1)
            manifest.write_text(json.dumps(meta))
            self.assertEqual(s.read_capture(run)[3], [{'status': 'ready'}])
            with self.assertRaisesRegex(ValueError, 'mode disagrees'):
                s.read_capture(run, cpu_only=True)
            for update in (dict(gpu_count=2), dict(event_count=2), dict(frame_count=0),
                           dict(status='failed'), dict(truncated_capacity=True), dict(mode='ring')):
                manifest.write_text(json.dumps(dict(meta, **update)))
                with self.assertRaises(ValueError):
                    s.read_capture(run)

    def test_pool_ordered_windows_without_crossing_marks(self):
        def advance(row):
            r = row.copy()
            for key, delta in [('present_id', 1), ('vr_frame_id', 1), ('start_tick', 20), ('end_tick', 20)]:
                if int(r[key]):
                    r[key] = str(int(r[key])+delta)
            return r
        cpu, frames, gpu = stereo()
        more_cpu, more_frames, more_gpu = [list(map(advance, rows)) for rows in stereo()]
        meta = dict(qpc_frequency=1000, start_tick=100, end_tick=140)
        log = ''.join(f'HandScript: mark {name} (tick {tick})\n' for name, tick in zip('abc', [100, 120, 140]))
        def pool(windows):
            capture = (meta, cpu + more_cpu[1:], frames + more_frames, gpu + more_gpu)
            return s.measure_windows(capture, log, windows, 0, None)
        ordered = ['a:b', 'b:c']
        count, data, seconds = pool(ordered)
        self.assertEqual(count, 2)
        self.assertEqual(seconds, .04)
        self.assertEqual(data['work'], [18, 18])
        self.assertEqual(data['scene_pass.gpu'], [4, 4])
        for bad in ([], ['a:c'], ordered[::-1], ['a:b', 'a:b']):
            with self.assertRaises(ValueError):
                pool(bad)
        more_cpu, more_frames, more_gpu = [list(map(advance, rows)) for rows in stereo(single=True)]
        with self.assertRaisesRegex(ValueError, 'different passes'):
            pool(ordered)
