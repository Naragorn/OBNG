#!/usr/bin/env python3
"""Checks of tools/release/mangohud.py."""
import importlib.util, os, sys
spec = importlib.util.spec_from_file_location('mangohud', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'mangohud.py'))
m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print('FAIL', what)


TEXT = '''os,cpu,gpu,ram,kernel,driver,cpuscheduler
Linux,7800X3D,4090,32,7.3,620,none
fps,frametime,cpu_load,cpu_power,gpu_load,cpu_temp,gpu_temp,gpu_core_clock,gpu_mem_clock,gpu_vram_used,gpu_power,ram_used,swap_used,process_rss,cpu_mhz,elapsed
100,10.0,5,0,50,40,40,2000,10000,3,200,10,0,1,5000,10000000
100,12.5,5,0,50,40,40,2000,10000,3,200,10,0,1,5000,22500000
bad,row
'''
r = m.rows(TEXT)
check(r == [(0.01, 10.0), (0.0225, 12.5)], 'the frame rows after the header, seconds and ms; a broken row left out')
check(m.rows('no header\n1,2\n') == [], 'no frame header: no rows')

frames = [(k * 0.01, 10.0) for k in range(1000)]  # ten seconds at 100 a second
for at in (2.4, 6.4):  # the pictures' long frames, 1.4 s after marks at 1.0 and 5.0 s
    frames[int(at * 100)] = (at, 50.0)
check(m.best_shift(frames, 100.0, [101.0, 105.0]) == 0.0, 'the long frames already in the picture windows: no shift')
shifted = [(t - 1.0, ms) for t, ms in frames]
check(abs(m.best_shift(shifted, 100.0, [101.0, 105.0]) - 1.0) < 0.03, 'a log named a second early: the long frames moved to 1.4 s after their marks')
check(m.best_shift([], 0.0, [1.0]) == 0.0 and m.best_shift(frames, 0.0, []) == 0.0, 'nothing to go by: no shift')

s = m.stretch(frames, 100.0, 100.5, 103.0, [101.0])
check(125 <= len(s) <= 131 and 50.0 not in s, 'the stretch without the picture window after its mark (1.8 to 3.6 s after the log\'s start)')
check(m.stretch(frames, 100.0, 200.0, 300.0, []) == [], 'a stretch outside the log')

sm = m.summary([10.0] * 98 + [20.0, 40.0], 16.7)
check(sm['frames'] == 100 and sm['fps'] == round(100 * 1000 / 1040, 1), 'frames a second over the time they took')
check(sm['work_median'] == 10.0 and sm['work_p99'] == 40.0 and sm['longest'] == 40.0, 'median, 99th percentile, longest')
check(sm['late_percent'] == 2.0 and sm['low1_fps'] == 25.0, 'the share over the limit and the 1 % low')
check(m.summary([], 16.7) is None, 'no frames')

check(m.start_of('Oblivion_2026-11-30_14-05-03.csv') is not None and m.start_of('x.csv') is None, 'the start from the name')

# The clock offset (wall minus monotonic) that held during the run: the marks count in the monotonic clock, MangoHud's
# log in wall time, and the offset changes with every boot (2026-12-07: after a reboot the runs of the evening before
# read with the new boot's offset had no frames between their marks).
journal = lambda wall: 1000.0 if wall < 500 else None
check(m.clock_offset(7.5, 100.0, 400.0, 9.0, journal) == 7.5, 'the offset recorded beside the run wins')
check(m.clock_offset(None, 100.0, 400.0, 9.0, journal) == 1000.0, 'none recorded: the journal\'s for the boot that ran then')
check(m.clock_offset(None, 600.0, 400.0, 9.0, journal) == 9.0, 'no journal entry, a run of this boot: the live offset')
check(m.clock_offset(None, 300.0, 400.0, 9.0, lambda wall: None) is None, 'a run of an earlier boot and no journal: none known')
check(m.read_clock('1796554483.780776\n') == 1796554483.780776 and m.read_clock('') is None and m.read_clock('x') is None,
      'clock.txt: one number')
print('mangohud-test:', 'FAILED' if failures else 'ok')
sys.exit(1 if failures else 0)
