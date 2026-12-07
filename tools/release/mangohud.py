#!/usr/bin/env python3
"""A flat run's frames from MangoHud's log (tools/measure-fight.sh FLAT=1 puts it into <run>/mangohud/), cut by the
hand script's marks (OBVR.log), in the shape of tools/release/beats.py: frames a second, the frame time's median and
99th percentile, the longest frame, the share over a limit.

MangoHud writes a row a frame: `frametime` in ms and `elapsed`, nanoseconds since its log started; the log's start is
in the file's name to the second (<process>_YYYY-MM-DD_HH-MM-SS.csv, local time). The marks' ticks are Proton's
QueryPerformanceCounter, CLOCK_MONOTONIC in 100 ns: turned into wall time with the offset between the two clocks that
held during the run (it changes with every boot and every suspend): the one measure-fight.sh wrote beside the run
(clock.txt), else the journal's for the boot that ran then, else - for a run of this boot - the live one. The second the name leaves open is found from the frames themselves: the harness's
picture of the game window costs one long frame 0.8 - 2.6 s after every mark, and the offset within +-1.2 s that puts
the most of those long frames there is taken.

Usage: mangohud.py <run folder> [--from MARK] [--to MARK] [--limit-ms 16.7]"""
import csv, datetime, glob, json, os, re, statistics, subprocess, sys, time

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


def read_clock(text):
    """clock.txt's offset (wall minus monotonic, seconds), None when it holds no number."""
    try:
        return float(text.split()[0])
    except (IndexError, ValueError):
        return None


def journal_offset(wall):
    """Wall minus monotonic of the boot that ran at a wall time, from the journal's last entry in the ten minutes before
    it (each entry carries both clocks of its boot); None when the journal has none."""
    try:
        out = subprocess.run(['journalctl', '-o', 'json', '-n', '1', '--since', f'@{int(wall) - 600}', '--until', f'@{int(wall)}'],
                             capture_output=True, text=True, timeout=30).stdout.splitlines()
        entry = json.loads(out[-1])
        return (int(entry['__REALTIME_TIMESTAMP']) - int(entry['__MONOTONIC_TIMESTAMP'])) / 1e6
    except (OSError, subprocess.SubprocessError, IndexError, KeyError, ValueError):
        return None


def clock_offset(recorded, run_wall, boot_wall, live, from_journal):
    """The offset that held during a run: recorded beside it; else the journal's for the boot that ran at run_wall;
    else the live one when the run is of this boot (it ended after boot_wall); else None."""
    if recorded is not None:
        return recorded
    found = from_journal(run_wall)
    if found is not None:
        return found
    return live if run_wall >= boot_wall else None


def run_offset(run):
    """clock_offset() for a run folder: its clock.txt, OBVR.log's time as the run's."""
    clock = os.path.join(run, 'clock.txt')
    live = time.time() - time.monotonic()
    offset = clock_offset(read_clock(open(clock).read()) if os.path.exists(clock) else None,
                          os.path.getmtime(os.path.join(run, 'OBVR.log')), live, live, journal_offset)
    if offset is None:
        sys.exit(f'{run}: ran before this boot, with no clock.txt and nothing in the journal - its marks cannot be placed')
    return offset


def read_run(run):
    """(marks {name: wall seconds}, frames, the log's start in wall seconds, the shift found, the clock offset) of a
    flat run."""
    logs = [p for p in sorted(glob.glob(os.path.join(run, 'mangohud', '*.csv'))) if 'oblivion' in os.path.basename(p).lower()
            and not p.endswith('_summary.csv')]
    if not logs:
        sys.exit(f'{run}: no MangoHud log of the game in mangohud/')
    path = max(logs, key=os.path.getsize)
    frames = rows(open(path, errors='ignore').read())
    offset = run_offset(run)
    marks = {m: int(t) / 1e7 + offset for m, t in re.findall(r'HandScript: mark (\S+) .*?tick (\d+)\)', open(os.path.join(run, 'OBVR.log'), errors='ignore').read())}
    start = start_of(path)
    shift = best_shift(frames, start, list(marks.values()))
    return marks, frames, start + shift, shift, offset


def main():
    def opt(name, default):
        return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default
    marks, frames, start, shift, _ = read_run(sys.argv[1])
    first, last = marks.get(opt('--from', ''), start), marks.get(opt('--to', ''), start + 1e6)
    result = summary(stretch(frames, start, first, last, list(marks.values())), float(opt('--limit-ms', '16.7')))
    print(f'{len(frames)} frames logged, the log\'s start shifted {shift:+.2f} s by the picture frames; {result}')


if __name__ == '__main__':
    main()
