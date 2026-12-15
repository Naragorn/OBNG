"""The release film's arithmetic (tools/release/make-video.py): when each filmed picture was on the headset, which
picture a moment of the video shows, and the numbers written beside it. Plain values only; checks in
filmlogic-test.py."""
import bisect, statistics


def lead_frames(frame_ticks, mark_tick, next_tick, calls):
    """A capture that began after the mark: how many frames lie between the mark and the capture's first one.
    `calls` are the scene calls (one a frame) from the mark to the next mark at `next_tick`. The frames the capture
    has up to that mark are counted; the ones after its end are taken at the rate of its last second. 0 when the
    capture covers the mark."""
    if not frame_ticks or frame_ticks[0] <= mark_tick:
        return 0
    inside = bisect.bisect_left(frame_ticks, next_tick)
    tail_seconds = max(0, next_tick - frame_ticks[-1]) / 1e7
    rate = len(frame_ticks) - bisect.bisect_right(frame_ticks, frame_ticks[-1] - 1e7)
    return max(0, round(calls - inside - tail_seconds * rate))


def picture_times(frame_ticks, mark_tick, every, count, lead=0):
    """The recorder films every `every`-th frame from the mark on: picture k is the k*every-th frame at or after the
    mark. `frame_ticks` has one tick for every frame the capture saw, none left out (a frame without a tick shifts
    every later picture). `lead` frames lie between the mark and a capture that began after it (lead_frames): they
    are spread evenly over that gap. Returns the seconds after the mark of the first `count` pictures (fewer when
    the frames end)."""
    first = bisect.bisect_left(frame_ticks, mark_tick)
    frames = frame_ticks[first:]
    if lead and frames and first == 0:
        gap = frames[0] - mark_tick
        frames = [mark_tick + gap * k / lead for k in range(lead)] + frames
    return [(tick - mark_tick) / 1e7 for tick in frames[::max(1, every)][:count]]


def picture_at(times, t):
    """The picture on the headset at `t`: the last one filmed at or before it (the first before any)."""
    return max(0, bisect.bisect_right(times, t) - 1)


def numbers_at(beats, mark_tick, t, window=1.0):
    """(frames a second, the work's median in ms) over the `window` seconds before `t` (seconds after the mark). A
    stretch without a beat's end in it lies inside one long frame: that frame's own rate and work."""
    ticks = [b['tick'] for b in beats]
    last = bisect.bisect_right(ticks, mark_tick + t * 1e7)
    first = bisect.bisect_left(ticks, mark_tick + (t - window) * 1e7)
    inside = beats[first:last]
    if not inside:
        covering = beats[max(0, min(len(beats) - 1, last - 1))] if beats else None
        return (round(1000.0 / covering['beat'], 1), round(covering['render'] + covering['update'], 1)) if covering else (0.0, 0.0)
    total = sum(b['beat'] for b in inside)
    return round(len(inside) * 1000.0 / total, 1), round(statistics.median(b['render'] + b['update'] for b in inside), 1)


def stutters_until(beats, mark_tick, t, limit_ms=1000.0 / 30.0):
    """(how many frames from the mark to `t` took `limit_ms` or longer, the longest frame of that stretch in ms). A
    frame counts once it has ended. 33.3 ms: a frame as long as two at 60 a second, three of a 90 Hz headset -
    OblivionPerfFix's benchmark counts the same."""
    ticks = [b['tick'] for b in beats]
    inside = beats[bisect.bisect_left(ticks, mark_tick):bisect.bisect_right(ticks, mark_tick + t * 1e7)]
    return sum(b['beat'] >= limit_ms for b in inside), round(max((b['beat'] for b in inside), default=0.0), 1)


def graph_points(beats, mark_tick, t, seconds, width, height, top_ms):
    """The beat lengths of the last `seconds` before `t` as (x, y) pixels in a box `width` by `height`: now at the right
    edge, 0 ms at the bottom, `top_ms` (and anything longer) at the top."""
    ticks = [b['tick'] for b in beats]
    first = bisect.bisect_left(ticks, mark_tick + (t - seconds) * 1e7)
    last = bisect.bisect_right(ticks, mark_tick + t * 1e7)
    points = []
    for b in beats[first:last]:
        age = t - (b['tick'] - mark_tick) / 1e7
        points.append((round(width * (1.0 - age / seconds)), round(height * (1.0 - min(b['beat'], top_ms) / top_ms))))
    return points


def flat_beats(frames, start_seconds):
    """The normal screen's frames in the beats' shape: MangoHud's (seconds since its log began, frame time in ms), the
    log's start in the marks' clock (CLOCK_MONOTONIC seconds). Each frame ends at its tick; its work is its time (no
    headset to wait for)."""
    return [{'tick': round((start_seconds + t) * 1e7), 'beat': ms, 'render': ms, 'update': 0.0} for t, ms in frames]


def recording_times(pts, recording_start, mark_seconds):
    """Seconds after the mark of a recording's pictures: their presentation times from the recording's start, the
    start and the mark in the same clock. Sorted."""
    return sorted(recording_start + p - mark_seconds for p in pts)


def where_text(flat, hz, cap):
    """The caption's words for where the film was taken: the flat screen (held at <cap> fps by MangoHud, or uncapped)
    or the headset at <hz>."""
    if not flat:
        return f'Pimax Dream Air picture size (4036 x 3376 an eye) at {hz:.0f} Hz'
    limit = f'held at {cap:.0f} fps' if cap else 'no frame cap'
    return f"a normal screen, 2560 x 1440, {limit}  ·  the numbers from MangoHud's frame log"


def caption_text(title, where, note, title_above):
    """The line under the pictures: the title (unless it stands above the pictures), where, the note."""
    return '  ·  '.join(([] if title_above else [title]) + [where] + ([note] if note else []) + ['played in real time'])
