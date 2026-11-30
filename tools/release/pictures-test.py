#!/usr/bin/env python3
"""Checks of tools/release/pictures.py's cut."""
import importlib.util, os, sys
spec = importlib.util.spec_from_file_location('pictures', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'pictures.py'))
p = importlib.util.module_from_spec(spec); spec.loader.exec_module(p)
checks = [(p.crop_box(4036, 3376) == (0, 553, 4036, 2823), 'a tall eye: the middle rows'),
          (p.crop_box(1920, 1080) == (0, 0, 1920, 1080), '16:9 already: the whole picture'),
          (p.crop_box(4000, 1000) == (1111, 0, 2889, 1000), 'a wide picture: the middle columns')]
failed = [what for ok, what in checks if not ok]
print('pictures-test:', 'FAILED ' + '; '.join(failed) if failed else 'ok')
sys.exit(1 if failed else 0)
