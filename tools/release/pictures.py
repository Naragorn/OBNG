#!/usr/bin/env python3
"""The release's screenshots from a run's eye pictures (OBVR's [Debug] EyeDump: OBVR-Eye-Left-<mark>.png, the whole
eye, 4036 x 3376 on the Dream Air): the eye's middle cut to 16:9 and scaled to 1920 x 1080, as Nexus asks.

Usage: pictures.py <run folder> <out folder> [--marks market-a,docks-b,...] [--eye Left] [--prefix name-]
Without --marks every mark's picture is taken. Needs Pillow."""
import glob, os, re, sys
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
    for path in sorted(glob.glob(os.path.join(run, f'OBVR-Eye-{eye}-*.png'))):
        mark = re.sub(rf'^OBVR-Eye-{eye}-', '', os.path.basename(path))[:-4]
        if mark.endswith('-f00') or (wanted and mark not in wanted.split(',')):
            continue
        picture = Image.open(path).convert('RGB')
        picture = picture.crop(crop_box(*picture.size)).resize((1920, 1080), Image.LANCZOS)
        target = os.path.join(out, f'{prefix}{mark}.jpg')
        picture.save(target, quality=93)
        print(target)


if __name__ == '__main__':
    main()
