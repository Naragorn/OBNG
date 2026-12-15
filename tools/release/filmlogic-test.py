#!/usr/bin/env python3
"""Checks of tools/release/filmlogic.py."""
import importlib.util, os, sys
spec = importlib.util.spec_from_file_location('filmlogic', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'filmlogic.py'))
f = importlib.util.module_from_spec(spec); spec.loader.exec_module(f)
failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print('FAIL', what)


SEC = 10000000
ticks = [SEC * k // 10 for k in range(40)]  # a beat every 0.1 s
check(f.picture_times(ticks, SEC, 1, 3) == [0.0, 0.1, 0.2], 'every frame from the mark')
check(f.picture_times(ticks, SEC + 1, 2, 3) == [0.0999999, 0.2999999, 0.4999999], 'every second frame, the first at or after the mark')
check(len(f.picture_times(ticks, 3 * SEC, 1, 100)) == 10, 'no more pictures than beats')
check(f.picture_times(ticks, 9 * SEC, 1, 5) == [] and f.picture_times([], 0, 1, 5) == [], 'no beats after the mark')
check(f.picture_times(ticks, 0, 0, 2) == [0.0, 0.1], 'every 0 is every frame')
late = [SEC * (30 + k) // 10 for k in range(40)]  # a capture that began 2 s after the mark at 1 s, ten frames a second
check(f.lead_frames(late, SEC, 6 * SEC, 50) == 20, 'the frames before a late capture: the calls between the marks less the captured ones')
check(f.lead_frames(late, SEC, 892 * SEC // 100, 80) == 20, 'the frames after the capture end at its last rate')
check(f.lead_frames(ticks, SEC, 3 * SEC, 99) == 0 and f.lead_frames([], 0, SEC, 5) == 0, 'a capture that covers the mark has no lead')
check(f.lead_frames(late, SEC, 6 * SEC, 10) == 0, 'never negative')
check(f.picture_times(late, SEC, 1, 23, 20) == [round(0.1 * k, 7) for k in range(20)] + [2.0, 2.1, 2.2], 'the lead spread over the gap, then frame by frame')
check(f.picture_times(late, SEC, 2, 12, 20)[9:] == [1.8, 2.0, 2.2], 'every second frame across the gap')
check(f.picture_times(ticks, SEC, 1, 3, 20) == [0.0, 0.1, 0.2], 'no lead when the capture covers the mark')

times = [0.0, 0.1, 0.5]
check(f.picture_at(times, -1) == 0 and f.picture_at(times, 0.0) == 0, 'before the first: the first')
check(f.picture_at(times, 0.3) == 1 and f.picture_at(times, 0.5) == 2 and f.picture_at(times, 9) == 2, 'the last filmed at or before')

beats = [{'tick': t, 'beat': 100.0, 'render': 60.0, 'update': 30.0} for t in ticks]
check(f.numbers_at(beats, 0, 2.0) == (10.0, 90.0), 'ten frames a second, 90 ms of work')
long = beats[:10] + [{'tick': SEC, 'beat': 2000.0, 'render': 1900.0, 'update': 50.0}] + [{'tick': 3 * SEC, 'beat': 100.0, 'render': 60.0, 'update': 30.0}]
check(f.numbers_at(long, 0, 2.5, 1.0) == (0.5, 1950.0), 'inside a long frame: its own rate and work')
check(f.numbers_at([], 0, 1.0) == (0.0, 0.0), 'no beats')
check(f.numbers_at(beats, 0, -5.0) == (10.0, 90.0), 'before the first beat: the first')

pts = f.graph_points(beats, 0, 2.0, 1.0, 100, 50, 200.0)
hitchy = [{'tick': k * SEC, 'beat': ms, 'render': ms, 'update': 0.0} for k, ms in enumerate((10.0, 40.0, 10.0, 33.4, 900.0, 10.0))]
check(f.stutters_until(hitchy, 0, 3.5) == (2, 40.0), 'two frames of 33.3 ms or more up to now, the longest of them')
check(f.stutters_until(hitchy, 0, 9.0) == (3, 900.0) and f.stutters_until(hitchy, 2 * SEC, 9.0) == (2, 900.0), 'counted from the mark only')
check(f.stutters_until(hitchy, 0, -1.0) == (0, 0.0) and f.stutters_until([], 0, 5.0) == (0, 0.0), 'nothing before the mark, no beats')
check(len(pts) == 11 and pts[-1] == (100, 25) and pts[0] == (0, 25), 'a second of beats across the box, 100 of 200 ms half way up')
check(f.graph_points(long, 0, 1.0, 0.05, 100, 50, 200.0) == [(100, 0)], 'a beat longer than the top stays at the top')
check(f.graph_points([], 0, 1.0, 1.0, 100, 50, 200.0) == [], 'no beats')
# The normal screen: MangoHud's frames (seconds since its log began, ms) as beats on the marks' clock.
flat = f.flat_beats([(0.5, 10.0), (0.52, 20.0)], 100.0)
check(flat == [{'tick': 1005000000, 'beat': 10.0, 'render': 10.0, 'update': 0.0},
               {'tick': 1005200000, 'beat': 20.0, 'render': 20.0, 'update': 0.0}], 'a frame ends at the log\'s start plus its elapsed')
check(f.numbers_at(f.flat_beats([(k / 100.0, 10.0) for k in range(300)], 0.0), 0, 2.0) == (100.0, 10.0), 'a hundred frames a second')
check(f.flat_beats([], 5.0) == [], 'no frames')
# The recording's pictures (presentation times from the recording's start) as seconds after the mark.
check(f.recording_times([0.0, 0.5, 0.25], 100.0, 101.0) == [-1.0, -0.75, -0.5], 'sorted, before the mark negative')
check(f.picture_at(f.recording_times([0.0, 0.5, 1.0, 1.5], 100.0, 100.6), 0.5) == 2, 'the picture on screen half a second after the mark')
check(f.recording_times([], 1.0, 2.0) == [], 'no pictures')
# The caption's words for where the film was taken.
check(f.where_text(True, 90, 0) == "a normal screen, 2560 x 1440, no frame cap  ·  the numbers from MangoHud's frame log", 'the flat screen, uncapped')
check(f.where_text(True, 90, 60) == "a normal screen, 2560 x 1440, held at 60 fps  ·  the numbers from MangoHud's frame log", 'the flat screen, held at 60 fps')
check(f.where_text(False, 90, 60) == 'Pimax Dream Air picture size (4036 x 3376 an eye) at 90 Hz', 'the headset (a cap is a flat setting)')
check(f.caption_text('Lake', 'a normal screen', 'note', True) == 'a normal screen  ·  note  ·  played in real time', 'title above the pictures: not again in the caption')
check(f.caption_text('Lake', 'the headset', '', False) == 'Lake  ·  the headset  ·  played in real time', 'no title above: the caption starts with it; no note')
print('filmlogic-test:', 'FAILED' if failures else 'ok')
sys.exit(1 if failures else 0)
