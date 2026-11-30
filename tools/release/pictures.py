#!/usr/bin/env python3
"""The release's screenshots from a run's pictures, the middle cut to 16:9 and scaled to 1920 x 1080, as Nexus asks:
OBVR's eye pictures ([Debug] EyeDump: OBVR-Eye-Left-<mark>.png, the whole eye, 4036 x 3376 on the Dream Air) or, where
a run has none, the first picture of each mark's film (the harness's --record, rec-<mark>.mp4: the right eye, filmed
at RECORD_WIDTH 1920; OBVR refused the eye pictures on 2026-11-30, "Render: the eye pictures at the mark refused").

Usage: pictures.py <run folder> <out folder> [--marks market-a,docks-b,...] [--eye Left] [--prefix name-]
Without --marks every mark's picture is taken. Needs Pillow and ffmpeg."""
import glob, os, re, subprocess, sys, tempfile
from PIL import Image

Image.MAX_IMAGE_PIXELS = None


def crop_box(width, height, ratio=16 / 9):
    """The largest box of `ratio` in the picture's middle: (left, top, right, bottom)."""
    if width / height > ratio:
        w = round(height * ratio)
        return ((width - w) // 2, 0, (width - w) // 2 + w, height)
    h = round(width / ratio)
    return (0, (height - h) // 2, width, (height - h) // 2 + h)


def main():
    def opt(name, default):
        return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default
    run, out = sys.argv[1], sys.argv[2]
    eye, wanted, prefix = opt('--eye', 'Left'), opt('--marks', ''), opt('--prefix', '')
    os.makedirs(out, exist_ok=True)
    sources = [(re.sub(rf'^OBVR-Eye-{eye}-', '', os.path.basename(p))[:-4], p) for p in sorted(glob.glob(os.path.join(run, f'OBVR-Eye-{eye}-*.png')))]
    if not sources:
        sources = [(os.path.basename(p)[4:-4], p) for p in sorted(glob.glob(os.path.join(run, 'rec-*.mp4')))]
    for mark, path in sources:
        if mark.endswith('-f00') or (wanted and mark not in wanted.split(',')):
            continue
        if path.endswith('.mp4'):
            with tempfile.TemporaryDirectory() as folder:
                frame = os.path.join(folder, 'frame.png')
                subprocess.run(['ffmpeg', '-v', 'error', '-y', '-ss', '0.1', '-i', path, '-frames:v', '1', frame], check=True)
                picture = Image.open(frame).convert('RGB')
                picture.load()
        else:
            picture = Image.open(path).convert('RGB')
        picture = picture.crop(crop_box(*picture.size)).resize((1920, 1080), Image.LANCZOS)
        target = os.path.join(out, f'{prefix}{mark}.jpg')
        picture.save(target, quality=93)
        print(target)


if __name__ == '__main__':
    main()
