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

    def test_invalid_options(self):
        for args in [('--hz', 'nan'), ('--skip-after', '-1'), ('--hz',), ('--hz', '0')]:
            self.assertIn('positive number', self.check_run(*args, fail=True))
        self.assertIn('choose either', self.check_run('--skip-after', '3', '--skip-pictures', fail=True))


if __name__ == '__main__':
    unittest.main()
