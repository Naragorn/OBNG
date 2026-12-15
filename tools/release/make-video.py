#!/usr/bin/env python3
"""The release's comparison film of one place: two film runs of the same hand script side by side (without OBNG on
the left, with it on the right), each played in real time - every filmed picture is shown from the moment its frame
was on the headset to the next one's (OBVR's capture of the same run gives the beats), so a game that misses beats
stutters in the film as it does in the headset. Under each picture the run's own numbers at that moment: frames a
second, the work of a frame in ms, the stutters counted since the film began (frames of 33.3 ms or more) with the
longest frame so far, and the beats of the last seconds as a graph against the headset's period.

The numbers are the film runs' own (the camera runs on both sides alike); the release's tables come from the runs
without the camera (tools/release/charts.py).

The normal screen's film (--flat): the two flat film runs' recordings of gamescope's stream
(tools/release/flat-record.sh, <rec>.mkv and <rec>.start), each picture shown from its presentation time on, and
MangoHud's frame log of the same run for the numbers (tools/release/mangohud.py). The recordings are 16:9: smaller
pictures, the title above them.

Usage: make-video.py <run without OBNG> <run with OBNG> <out.mp4> --title "Anvil harbour, Better Cities"
           [--mark film] [--from 3] [--seconds 32] [--every-left 1] [--every-right 1] [--hz 90] [--fps 60]
           [--flat <rec without>,<rec with>] [--cap 60] [--sides "Without WaterAA,With WaterAA"] [--note "a crop of the eye"]
Needs ffmpeg, Pillow and numpy. Arithmetic: filmlogic.py (checks filmlogic-test.py)."""
import importlib.util, json, os, re, subprocess, sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))


def load(name):
    spec = importlib.util.spec_from_file_location(name, os.path.join(HERE, name + '.py'))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


beats_tool, logic, mangohud_tool = load('beats'), load('filmlogic'), load('mangohud')
W, H, PANE_W = 1920, 1080, 960
CAPTION, BAND = 36, 240  # the strip between the pictures and the numbers; the numbers
FLAT = '--flat' in sys.argv
PANE_H = 540 if FLAT else H - CAPTION - BAND  # the normal screen's 16:9, the eye's 960 x 804
TOP = H - PANE_H - CAPTION - BAND  # the title above the pictures (the normal screen only)
FLAT_LIMIT_MS = 1000.0 / 60.0
GRAPH = (560, 46, 368, 172)  # x, y in the band, width, height
GRAPH_SECONDS, GRAPH_TOP_MS = 6.0, 50.0
BACK, RULE, TEXT, DIM = (13, 15, 18), (44, 49, 56), (236, 238, 240), (139, 146, 155)
SIDE_COLOURS = ((231, 102, 36), (51, 140, 237))
LATE = (255, 92, 92)


def font(weight, size):
    for path in (f'/usr/share/fonts/OTF/SpaceGrotesk-{weight}.otf', '/usr/share/fonts/TTF/DejaVuSans-Bold.ttf'):
        if os.path.exists(path):
            return ImageFont.truetype(path, size)
    return ImageFont.load_default()


FONTS = {'label': font('SemiBold', 28), 'big': font('Bold', 96), 'unit': font('Medium', 30), 'small': font('Regular', 22), 'tiny': font('Regular', 18), 'mid': font('Bold', 64)}


def opt(name, default):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default


SIDES = opt('--sides', 'Without OBNG,With OBNG').split(',')  # another plugin's film: "Without WaterAA,With WaterAA"


class Film:
    """One side: the film's pictures read in order, and the run's beats."""

    def __init__(self, run, mark, every):
        self.path = os.path.join(run, f'rec-{mark}.mp4')
        marks, self.beats = beats_tool.read_run(run, skip_pictures=False)
        self.mark = marks[mark]
        probe = subprocess.run(['ffprobe', '-v', 'error', '-select_streams', 'v:0', '-count_packets', '-show_entries', 'stream=nb_read_packets',
                                '-of', 'json', self.path], capture_output=True, text=True, check=True)
        self.count = int(json.loads(probe.stdout)['streams'][0]['nb_read_packets'])
        # Every frame's tick, not the beats': the beats leave frames out (behind a menu), and a picture is a frame.
        order, ticks = beats_tool.frames(run)
        at = [name for name, _, _ in order].index(mark)
        # A capture that began after the mark (a game that starts faster reaches the mark sooner): the frames before it.
        self.lead = logic.lead_frames(ticks, self.mark, order[at + 1][1], order[at + 1][2] - order[at][2]) if at + 1 < len(order) else 0
        self.late = max(0.0, (ticks[0] - self.mark) / 1e7) if ticks else 0.0
        self.times = logic.picture_times(ticks, self.mark, every, self.count, self.lead)
        if not self.times:
            sys.exit(f'{run}: no beats after the mark {mark} - does the capture cover the film?')
        self.pipe = subprocess.Popen(['ffmpeg', '-v', 'error', '-i', self.path, '-vf', f'scale={PANE_W}:{PANE_H}:flags=lanczos', '-f', 'rawvideo',
                                      '-pix_fmt', 'rgb24', '-'], stdout=subprocess.PIPE)
        self.index, self.picture = -1, None

    def at(self, t):
        return read_up_to(self, logic.picture_at(self.times, t))


class FlatFilm:
    """One side on the normal screen: the recording's pictures at their presentation times, MangoHud's frames."""

    def __init__(self, run, rec, mark):
        self.path = rec + '.mkv'
        ticks = dict(re.findall(r'HandScript: mark (\S+) .*?tick (\d+)\)', open(os.path.join(run, 'OBVR.log'), errors='ignore').read()))
        self.mark = int(ticks[mark])
        _, frames, start_wall, _, offset = mangohud_tool.read_run(run)
        self.beats = logic.flat_beats(frames, start_wall - offset)
        probe = subprocess.run(['ffprobe', '-v', 'error', '-select_streams', 'v:0', '-show_entries', 'packet=pts_time', '-of', 'csv=p=0',
                                self.path], capture_output=True, text=True, check=True)
        pts = [float(line) for line in probe.stdout.split() if line and line != 'N/A']
        self.times = logic.recording_times(pts, float(open(rec + '.start').read()), self.mark / 1e7)
        self.count = len(self.times)
        # Every picture once, as recorded (no frames doubled or dropped to a fixed rate): their times are self.times.
        self.pipe = subprocess.Popen(['ffmpeg', '-v', 'error', '-i', self.path, '-fps_mode', 'passthrough', '-vf', f'scale={PANE_W}:{PANE_H}:flags=lanczos',
                                      '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-'], stdout=subprocess.PIPE)
        self.index, self.picture = -1, None

    def at(self, t):
        return read_up_to(self, logic.picture_at(self.times, t))


def read_up_to(film, want):
    """The film's picture number `want`, read on from the last one read."""
    while film.index < want:
        raw = film.pipe.stdout.read(PANE_W * PANE_H * 3)
        if len(raw) < PANE_W * PANE_H * 3:
            break
        film.picture = np.frombuffer(raw, np.uint8).reshape(PANE_H, PANE_W, 3)
        film.index += 1
    return film.picture


def band(film, side, t, shown, period):
    """The numbers and the graph under one picture. `shown` are the numbers held for a quarter of a second."""
    name, colour = SIDES[side], SIDE_COLOURS[side]
    image = Image.new('RGB', (PANE_W, BAND), BACK)
    draw = ImageDraw.Draw(image)
    fps, work, stutters, longest = shown
    draw.rectangle((32, 20, 46, 34), fill=colour)
    draw.text((56, 8), name, font=FONTS['label'], fill=TEXT)
    number = f'{fps if FLAT else min(fps, 1000.0 / period):.0f}'
    draw.text((30, 38), number, font=FONTS['big'], fill=TEXT)
    draw.text((38 + draw.textlength(number, font=FONTS['big']), 100), 'fps', font=FONTS['unit'], fill=DIM)
    draw.text((32, 152), f'{work:.1f} ms a frame', font=FONTS['unit'], fill=TEXT)
    draw.text((32, 194), f'{period:.1f} ms is 60 fps' if FLAT else f'{period:.1f} ms is the headset\'s limit', font=FONTS['tiny'], fill=DIM)
    sx = 318  # the stutters' column, between the frame rate and the graph
    draw.text((sx, 46), f'{stutters}', font=FONTS['mid'], fill=LATE if stutters else TEXT)
    draw.text((sx + 12 + draw.textlength(f'{stutters}', font=FONTS['mid']), 78), 'stutters', font=FONTS['unit'], fill=DIM)
    draw.text((sx, 152), f'longest {longest:.0f} ms', font=FONTS['unit'], fill=TEXT)
    draw.text((sx, 194), 'frames of 33 ms or more', font=FONTS['tiny'], fill=DIM)
    gx, gy, gw, gh = GRAPH
    draw.text((gx, 12), f'frame times, last {GRAPH_SECONDS:.0f} s', font=FONTS['small'], fill=DIM)
    draw.rectangle((gx, gy, gx + gw, gy + gh), outline=RULE)
    limit = gy + round(gh * (1.0 - period / GRAPH_TOP_MS))
    for x in range(gx, gx + gw, 12):
        draw.line((x, limit, x + 6, limit), fill=DIM)
    draw.text((gx + gw - 62, limit - 24), f'{1000.0 / period:.0f} {"fps" if FLAT else "Hz"}', font=FONTS['tiny'], fill=DIM)
    points = logic.graph_points(film.beats, film.mark, t, GRAPH_SECONDS, gw, gh, GRAPH_TOP_MS)
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        late = (GRAPH_TOP_MS * (1.0 - y1 / gh)) > 1.5 * period
        draw.line((gx + x0, gy + y0, gx + x1, gy + y0), fill=colour, width=2)
        draw.line((gx + x1, gy + y0, gx + x1, gy + y1), fill=LATE if late else colour, width=2)
    return np.asarray(image)


def main():
    left_run, right_run, out = sys.argv[1:4]
    mark, start, seconds = opt('--mark', 'film'), float(opt('--from', '3')), float(opt('--seconds', '32'))
    hz, fps, title = float(opt('--hz', '90')), int(opt('--fps', '60')), opt('--title', '')
    if FLAT:
        recs = opt('--flat', '').split(',')
        films, period = [FlatFilm(left_run, recs[0], mark), FlatFilm(right_run, recs[1], mark)], FLAT_LIMIT_MS
    else:
        films, period = [Film(left_run, mark, int(opt('--every-left', '1'))), Film(right_run, mark, int(opt('--every-right', '1')))], 1000.0 / hz
    for name, film in zip(('left', 'right'), films):
        print(f'{name}: {film.count} pictures over {film.times[-1]:.1f} s, {len(film.times)} placed')
        if getattr(film, 'late', 0.0) > 0.05:
            print(f'{name}: the capture began {film.late:.2f} s after the mark - {film.lead} pictures spread over that gap, no numbers there; '
                  f'start the film after it (--from)')
    encoder = subprocess.Popen(['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', f'{W}x{H}', '-r', str(fps), '-i', '-',
                                '-c:v', 'libx264', '-preset', 'slow', '-crf', '17', '-pix_fmt', 'yuv420p', '-movflags', '+faststart', out],
                               stdin=subprocess.PIPE)
    canvas = np.zeros((H, W, 3), np.uint8)
    canvas[:] = BACK
    shown = [None, None]
    caption = Image.new('RGB', (W, CAPTION), BACK)
    where = logic.where_text(FLAT, hz, float(opt('--cap', '0')))  # --cap: MangoHud's fps_limit of the flat runs
    note = opt('--note', '')  # e.g. "a crop of the eye, enlarged"
    ImageDraw.Draw(caption).text((32, 8), logic.caption_text(title, where, note, bool(TOP)), font=FONTS['tiny'], fill=DIM)
    caption = np.asarray(caption)
    if TOP:
        heading = Image.new('RGB', (W, TOP), BACK)
        ImageDraw.Draw(heading).text((32, TOP - 120), title, font=FONTS['big'], fill=TEXT)
        canvas[:TOP] = np.asarray(heading)
    for n in range(int(seconds * fps)):
        t = start + n / fps
        for side, film in enumerate(films):
            if n % max(1, fps // 4) == 0:
                shown[side] = logic.numbers_at(film.beats, film.mark, t) + logic.stutters_until(film.beats, film.mark + start * 1e7, t - start)
            x = side * PANE_W
            canvas[TOP:TOP + PANE_H, x:x + PANE_W] = film.at(t)
            canvas[TOP + PANE_H + CAPTION:, x:x + PANE_W] = band(film, side, t, shown[side], period)
        canvas[TOP:, PANE_W - 1:PANE_W + 1] = BACK
        canvas[TOP + PANE_H:TOP + PANE_H + CAPTION, :] = caption
        encoder.stdin.write(canvas.tobytes())
    encoder.stdin.close()
    encoder.wait()
    for film in films:
        film.pipe.kill()
    print('written', out)


if __name__ == '__main__':
    main()
