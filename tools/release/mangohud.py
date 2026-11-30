#!/usr/bin/env python3
"""A flat run's frames from MangoHud's log (tools/measure-fight.sh FLAT=1 puts it into <run>/mangohud/), cut by the
hand script's marks (OBVR.log), in the shape of tools/release/beats.py: frames a second, the frame time's median and
99th percentile, the longest frame, the share over a limit.

MangoHud writes a row a frame: `frametime` in ms and `elapsed`, nanoseconds since its log started; the log's start is
in the file's name to the second (<process>_YYYY-MM-DD_HH-MM-SS.csv, local time). The marks' ticks are Proton's
QueryPerformanceCounter, CLOCK_MONOTONIC in 100 ns: turned into wall time with this machine's offset between the two
clocks (valid until a reboot). The second the name leaves open is found from the frames themselves: the harness's
picture of the game window costs one long frame 0.8 - 2.6 s after every mark, and the offset within +-1.2 s that puts
the most of those long frames there is taken.

Usage: mangohud.py <run folder> [--from MARK] [--to MARK] [--limit-ms 16.7]"""
import csv, datetime, glob, os, re, statistics, sys, time

PICTURE_AFTER = (0.8, 2.6)  # seconds after a mark: the harness's picture of the game window


def rows(text):
    """(elapsed seconds, frametime ms) a frame from a MangoHud CSV's text (the frame header found by its columns)."""
    lines = text.splitlines()
    start = next((i for i, line in enumerate(lines) if line.startswith('fps,frametime,')), None)
    if start is None:
        return []
    out = []
    for row in csv.DictReader(lines[start:]):
        try:
            out.append((int(row['elapsed']) / 1e9, float(row['frametime'])))
        except (KeyError, TypeError, ValueError):
            continue
    return out


def best_shift(frames, start, marks, span=1.2, step=0.02):
    """The shift (seconds, added to `start`) within +-span that puts the most of the frames' longest tenth into the
    picture windows after the marks, and of those shifts the one that puts them nearest 1.4 s after their marks (where
    the picture's long frame was measured, 2026-11-25). frames: (elapsed, ms); start, marks: wall seconds."""
    if not frames or not marks:
        return 0.0
    cut = sorted(ms for _, ms in frames)[int(0.9 * (len(frames) - 1))]
    long = [t for t, ms in frames if ms > cut]
    best, best_score = 0.0, None
    for k in range(-round(span / step), round(span / step) + 1):
        shift = k * step
        after = [start + shift + t - m for t in long for m in marks if PICTURE_AFTER[0] <= start + shift + t - m <= PICTURE_AFTER[1]]
        score = (len(after), -sum(abs(a - 1.4) for a in after), -abs(shift))
        if best_score is None or score > best_score:
            best, best_score = shift, score
    return round(best, 2)


def stretch(frames, start, first, last, marks):
    """The frame times (ms) of the frames that ended between two wall times, the picture windows left out."""
    out = []
    for t, ms in frames:
        at = start + t
        if first <= at <= last and not any(PICTURE_AFTER[0] <= at - m <= PICTURE_AFTER[1] for m in marks):
            out.append(ms)
    return out


def summary(frame_ms, limit_ms):
    if not frame_ms:
        return None
    ordered = sorted(frame_ms)
    total = sum(frame_ms)
    return {'frames': len(frame_ms), 'seconds': round(total / 1000.0, 2), 'fps': round(len(frame_ms) * 1000.0 / total, 1),
            'work_median': round(statistics.median(frame_ms), 2), 'work_p99': round(ordered[min(len(ordered) - 1, int(0.99 * len(ordered)))], 2),
            'longest': round(ordered[-1], 1), 'late_percent': round(100.0 * sum(ms > limit_ms for ms in frame_ms) / len(frame_ms), 2),
            'low1_fps': round(1000.0 / statistics.mean(ordered[-max(1, len(ordered) // 100):]), 1)}


def start_of(name):
    """The log's start in wall seconds from its file name (local time)."""
    found = re.search(r'(\d{4}-\d\d-\d\d_\d\d-\d\d-\d\d)\.csv$', name)
    return time.mktime(datetime.datetime.strptime(found.group(1), '%Y-%m-%d_%H-%M-%S').timetuple()) if found else None


def read_run(run):
    """(marks {name: wall seconds}, frames, the log's start in wall seconds, the shift found) of a flat run."""
    logs = [p for p in sorted(glob.glob(os.path.join(run, 'mangohud', '*.csv'))) if 'oblivion' in os.path.basename(p).lower()
            and not p.endswith('_summary.csv')]
    if not logs:
        sys.exit(f'{run}: no MangoHud log of the game in mangohud/')
    path = max(logs, key=os.path.getsize)
    frames = rows(open(path, errors='ignore').read())
    offset = time.time() - time.monotonic()
    marks = {m: int(t) / 1e7 + offset for m, t in re.findall(r'HandScript: mark (\S+) .*?tick (\d+)\)', open(os.path.join(run, 'OBVR.log'), errors='ignore').read())}
    start = start_of(path)
    shift = best_shift(frames, start, list(marks.values()))
    return marks, frames, start + shift, shift


def main():
    def opt(name, default):
        return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default
    marks, frames, start, shift = read_run(sys.argv[1])
    first, last = marks.get(opt('--from', ''), start), marks.get(opt('--to', ''), start + 1e6)
    result = summary(stretch(frames, start, first, last, list(marks.values())), float(opt('--limit-ms', '16.7')))
    print(f'{len(frames)} frames logged, the log\'s start shifted {shift:+.2f} s by the picture frames; {result}')


if __name__ == '__main__':
    main()
