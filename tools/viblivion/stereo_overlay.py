#!/usr/bin/env python3
"""Opt-in experiment. Apply once after the guarded build."""

import shutil

from bench_frames import require
from bench_plan import HERE
from guarded_overlay import replace
from merge_xr import ROOT


def main():
    src = ROOT/'fork/src'
    require(src.resolve() == src and (ROOT/'Oblivion.reference').is_file(), 'expected the private guarded build')
    main = src/'Oblivion/Misc/Main.cpp'
    header, body = src/'VR/Stereo.h', src/'VR/Stereo.cpp'
    marker = 'void DrawFrame(Main* apMain)'
    signature = marker.replace('void', 'bool')
    h = replace(header.read_text(), marker, signature)
    code = replace(body.read_text(), marker, signature)
    code = replace(code, 'apMain->DrawWorld(0);\n        return;', 'apMain->DrawWorld(0);\n        return false;')
    code = replace(code, '    Mirror();\n}', '    Mirror();\n    return true;\n}')
    app = replace(main.read_text(), 'void Main::Swap()', '#include "BenchStereoRelease.h"\nvoid Main::Swap()')
    app = replace(app, '        if (vr::Enabled())\n            vr::DrawFrame(this);',
                  '        if (vr::Enabled()) BenchDrawStereo(this);')
    # Keep the new call site smaller than the original swap function.
    app = replace(app, '        else\n            DrawWorld(0);', '        else DrawWorld(0);')
    shutil.copyfile(HERE/'BenchStereoRelease.h', main.parent/'BenchStereoRelease.h')
    for path, text in ((header, h), (body, code), (main, app)):
        path.write_text(text)


if __name__ == '__main__':
    main()
