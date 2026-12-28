"""Small end-to-end checks for ride-frame-split.py, using a synthetic 10 Hz trace."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


class RideTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.run_dir = Path(tmp.name)
        self.cap = self.run_dir / 'OBVR-performance-1'
        self.cap.mkdir()
        (self.run_dir / 'OBVR.log').write_text(
            'HandScript: mark ride (tick 1000000)\n'
            'HandScript: mark middle (tick 3500000)\n'
            'HandScript: mark ride-120 (tick 6000000)\n')
        (self.cap / 'cpu_events.csv').write_text(
            'event_type,start_tick,end_tick\n'
            'poses_wait,800000,1000000\npresent,1400000,1500000\n'
            'poses_wait,1800000,2000000\npresent,2400000,2500000\n'
            'poses_wait,3800000,4000000\npresent,4400000,4500000\n'
            'poses_wait,5800000,6000000\n')
        (self.cap / 'frames.csv').write_text(
            'start_tick,delivered_mode\n1400000,world_dual\n2400000,world_dual\n4400000,world_dual\n')

    def check_run(self, *args, fail=False):
        script = Path(__file__).with_name('ride-frame-split.py')
        result = subprocess.run([sys.executable, script, self.run_dir, *args], text=True, capture_output=True)
        self.assertEqual(result.returncode, int(fail), result.stderr)
        return result.stderr if fail else result.stdout

    def test_fixed_period_when_most_intervals_are_double(self):
        self.assertIn('missed beats: 0 ', self.check_run())
        output = self.check_run('--hz', '10')
        self.assertIn('missed beats: 2 ', output)
        self.assertIn('work mean / max 146.67 / 180.00', output)
        self.assertIn('interval mean / max 166.67 / 200.00', output)
        self.assertIn('work p95 180.00 ms, over budget 2/3', output)
        self.assertIn('over budget 2/3', self.check_run('--hz', '12.5'))
        self.assertIn('over budget 0/3', self.check_run('--hz', '5'))

    def test_overlap_with_mark_and_exact_end_of_exclusion(self):
        output = self.check_run('--hz', '10', '--skip-after', '0.05')
        self.assertIn('2 left out', output)
        self.assertIn('missed beats: 1 (100.00 %)', output)
        self.assertIn('no complete beats', self.check_run('--skip-after', '1', fail=True))

    def test_multiple_captures_need_legacy_name(self):
        other = self.run_dir / 'OBVR-performance-2'
        other.mkdir()
        (other / 'cpu_events.csv').touch()
        self.assertIn('found 2', self.check_run(fail=True))
        self.cap.rename(self.run_dir / 'OBVR-performance-1-5')
        self.assertIn('3 beats', self.check_run('--skip-pictures'))

    def test_birds_exclude_screenshots_and_pose_waits(self):
        path = self.run_dir / 'plugin-logs' / 'OBNG.log'
        path.parent.mkdir()
        def record(end, ms, source):
            return (f'BirdSound: end {end} folder generic source {source} total {ms} '
                    'pick 0.1 open 0.2 create 0.3 copy 0.4 ms\n')
        path.write_text('BirdSound: WAV buffer probe at 006AAF23 installed\n' +
                        record(1200000, 15, 'first') + record(2100000, 3, 'prepared') +
                        record(2450000, 1, 'memory') + record(3900000, 12, 'first'))
        # The 0.05 s exclusion includes the first and second beats.
        output = self.check_run('--birds', '--skip-after', '0.05')
        self.assertIn('work intervals 0', output)
        output = self.check_run('--birds')
        self.assertIn('work intervals 3', output)
        self.assertIn('source counts first 1, memory 1, prepared 1', output)
        self.assertIn('total mean / max 6.3333 / 15.0000 ms', output)
        self.assertIn('open mean / max 0.2000 / 0.2000 ms', output)

    def test_birds_refuse_incomplete_capture(self):
        path = self.run_dir / 'plugin-logs' / 'OBNG.log'
        self.assertIn('missing', self.check_run('--birds', fail=True))
        path.parent.mkdir()
        path.write_text('BirdSound: WAV buffer probe at 006AAF23 refused\n')
        self.assertIn('no installed', self.check_run('--birds', fail=True))
        for line, message in [('dropped 1', 'incomplete'), ('end bad', 'unreadable')]:
            path.write_text(f'BirdSound: WAV buffer probe at 006AAF23 installed\nBirdSound: {line}\n')
            self.assertIn(message, self.check_run('--birds', fail=True))

    def test_invalid_options(self):
        for args in [('--hz', 'nan'), ('--skip-after', '-1'), ('--hz',), ('--hz', '0')]:
            self.assertIn('positive number', self.check_run(*args, fail=True))
        self.assertIn('choose either', self.check_run('--skip-after', '3', '--skip-pictures', fail=True))


if __name__ == '__main__':
    unittest.main()
