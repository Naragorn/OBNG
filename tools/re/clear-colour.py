#!/usr/bin/env python3
"""Pixels of the clear colour in a run's left-eye dumps (OBVR-Eye-Left-<mark>[-fNN].png), right half: where nothing
was drawn and the eye shows the device's clear colour (18, 27, 27). The occlusion culler's picture gate of the prison
bars (docs/subsystems/occlusion-cull.md, "The prison bars defect"): a culler that takes a see-through surface for cover
leaves out what stands behind it, and the clear colour shows there. The dumps are counted on several processes.
Usage: clear-colour.py <run folder>... [--all]   (--all lists every dump, else only those with clear-colour pixels)"""
import glob, os, sys
from multiprocessing import Pool

import numpy as np
from PIL import Image


def count(path):
    picture = np.asarray(Image.open(path).convert('RGB'))
    right = picture[:, picture.shape[1] // 2:, :]
    return int(((right[:, :, 0] == 18) & (right[:, :, 1] == 27) & (right[:, :, 2] == 27)).sum())


if __name__ == '__main__':
    for run in [a for a in sys.argv[1:] if os.path.isdir(a)]:
        files = sorted(glob.glob(os.path.join(run, 'OBVR-Eye-Left-*.png')))
        with Pool(min(12, os.cpu_count() or 1)) as pool:
            counts = pool.map(count, files)
        for f, n in zip(files, counts):
            if n or '--all' in sys.argv:
                print(f"  {os.path.basename(f)}: {n}")
        print(f"{os.path.basename(os.path.normpath(run))}: {len(files)} left-eye dumps, {sum(1 for n in counts if n)} with clear-colour pixels, {sum(counts)} in all")
