#!/usr/bin/env python3
"""The release's comparison film of one place: two film runs of the same hand script side by side (without OBNG on
the left, with it on the right), each played in real time - every filmed picture is shown from the moment its frame
was on the headset to the next one's (OBVR's capture of the same run gives the beats), so a game that misses beats
stutters in the film as it does in the headset. Under each picture the run's own numbers at that moment: frames a
second, the work of a frame in ms, and the beats of the last seconds as a graph against the headset's period.

The numbers are the film runs' own (the camera runs on both sides alike); the release's tables come from the runs
without the camera (tools/release/charts.py).

Usage: make-video.py <run without OBNG> <run with OBNG> <out.mp4> --title "Anvil harbour, Better Cities"
           [--mark film] [--from 3] [--seconds 32] [--every-left 1] [--every-right 1] [--hz 90] [--fps 60]
Needs ffmpeg, Pillow and numpy. Arithmetic: filmlogic.py (checks filmlogic-test.py)."""
import importlib.util, json, os, subprocess, sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))


def load(name):
    spec = importlib.util.spec_from_file_location(name, os.path.join(HERE, name + '.py'))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


beats_tool, logic = load('beats'), load('filmlogic')
W, H, PANE_W, PANE_H = 1920, 1080, 960, 804
CAPTION = 36  # the strip between the pictures and the numbers
BAND = H - PANE_H - CAPTION
GRAPH = (400, 46, 520, 172)  # x, y in the band, width, height
GRAPH_SECONDS, GRAPH_TOP_MS = 6.0, 50.0
BACK, RULE, TEXT, DIM = (13, 15, 18), (44, 49, 56), (236, 238, 240), (139, 146, 155)
SIDES = [("Without OBNG", (231, 102, 36)), ("With OBNG", (51, 140, 237))]
LATE = (255, 92, 92)


def font(weight, size):
    for path in (f'/usr/share/fonts/OTF/SpaceGrotesk-{weight}.otf', '/usr/share/fonts/TTF/DejaVuSans-Bold.ttf'):
        if os.path.exists(path):
            return ImageFont.truetype(path, size)
    return ImageFont.load_default()


FONTS = {'label': font('SemiBold', 28), 'big': font('Bold', 96), 'unit': font('Medium', 30), 'small': font('Regular', 22), 'tiny': font('Regular', 18)}


def opt(name, default):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default


class Film:
    """One side: the film's pictures read in order, and the run's beats."""

    def __init__(self, run, mark, every):
        self.path = os.path.join(run, f'rec-{mark}.mp4')
        marks, self.beats = beats_tool.read_run(run, skip_pictures=False)
        self.mark = marks[mark]
        probe = subprocess.run(['ffprobe', '-v', 'error', '-select_streams', 'v:0', '-count_packets', '-show_entries', 'stream=nb_read_packets',
                                '-of', 'json', self.path], capture_output=True, text=True, check=True)
        self.count = int(json.loads(probe.stdout)['streams'][0]['nb_read_packets'])
        self.times = logic.picture_times([b['tick'] for b in self.beats], self.mark, every, self.count)
        if not self.times:
            sys.exit(f'{run}: no beats after the mark {mark} - does the capture cover the film?')
        self.pipe = subprocess.Popen(['ffmpeg', '-v', 'error', '-i', self.path, '-vf', f'scale={PANE_W}:{PANE_H}:flags=lanczos', '-f', 'rawvideo',
                                      '-pix_fmt', 'rgb24', '-'], stdout=subprocess.PIPE)
        self.index, self.picture = -1, None

    def at(self, t):
        want = logic.picture_at(self.times, t)
        while self.index < want:
            raw = self.pipe.stdout.read(PANE_W * PANE_H * 3)
            if len(raw) < PANE_W * PANE_H * 3:
                break
            self.picture = np.frombuffer(raw, np.uint8).reshape(PANE_H, PANE_W, 3)
            self.index += 1
        return self.picture


def band(film, side, t, shown, period):
    """The numbers and the graph under one picture. `shown` are the numbers held for a quarter of a second."""
    name, colour = SIDES[side]
    image = Image.new('RGB', (PANE_W, BAND), BACK)
    draw = ImageDraw.Draw(image)
    fps, work = shown
    draw.rectangle((32, 20, 46, 34), fill=colour)
    draw.text((56, 8), name, font=FONTS['label'], fill=TEXT)
    number = f'{min(fps, 1000.0 / period):.0f}'
    draw.text((30, 38), number, font=FONTS['big'], fill=TEXT)
    draw.text((38 + draw.textlength(number, font=FONTS['big']), 100), 'fps', font=FONTS['unit'], fill=DIM)
    draw.text((32, 152), f'{work:.1f} ms a frame', font=FONTS['unit'], fill=TEXT)
    draw.text((32, 194), f'{period:.1f} ms is the headset\'s limit', font=FONTS['tiny'], fill=DIM)
    gx, gy, gw, gh = GRAPH
    draw.text((gx, 12), f'frame times, last {GRAPH_SECONDS:.0f} s', font=FONTS['small'], fill=DIM)
    draw.rectangle((gx, gy, gx + gw, gy + gh), outline=RULE)
    limit = gy + round(gh * (1.0 - period / GRAPH_TOP_MS))
    for x in range(gx, gx + gw, 12):
        draw.line((x, limit, x + 6, limit), fill=DIM)
    draw.text((gx + gw - 62, limit - 24), f'{1000.0 / period:.0f} Hz', font=FONTS['tiny'], fill=DIM)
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
    period = 1000.0 / hz
    films = [Film(left_run, mark, int(opt('--every-left', '1'))), Film(right_run, mark, int(opt('--every-right', '1')))]
    for name, film in zip(('left', 'right'), films):
        print(f'{name}: {film.count} pictures over {film.times[-1]:.1f} s, {len(film.times)} placed')
    encoder = subprocess.Popen(['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', f'{W}x{H}', '-r', str(fps), '-i', '-',
                                '-c:v', 'libx264', '-preset', 'slow', '-crf', '17', '-pix_fmt', 'yuv420p', '-movflags', '+faststart', out],
                               stdin=subprocess.PIPE)
    canvas = np.zeros((H, W, 3), np.uint8)
    shown = [None, None]
    caption = Image.new('RGB', (W, CAPTION), BACK)
    ImageDraw.Draw(caption).text((32, 8), f'{title}  ·  Pimax Dream Air picture size (4036 x 3376 an eye) at {hz:.0f} Hz  ·  played in real time',
                                 font=FONTS['tiny'], fill=DIM)
    caption = np.asarray(caption)
    for n in range(int(seconds * fps)):
        t = start + n / fps
        for side, film in enumerate(films):
            if n % max(1, fps // 4) == 0:
                shown[side] = logic.numbers_at(film.beats, film.mark, t)
            x = side * PANE_W
            canvas[:PANE_H, x:x + PANE_W] = film.at(t)
            canvas[PANE_H + CAPTION:, x:x + PANE_W] = band(film, side, t, shown[side], period)
        canvas[:, PANE_W - 1:PANE_W + 1] = BACK
        canvas[PANE_H:PANE_H + CAPTION, :] = caption
        encoder.stdin.write(canvas.tobytes())
    encoder.stdin.close()
    encoder.wait()
    for film in films:
        film.pipe.kill()
    print('written', out)


if __name__ == '__main__':
    main()
