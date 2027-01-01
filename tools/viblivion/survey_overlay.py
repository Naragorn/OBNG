#!/usr/bin/env python3
"""Stage a shared private coverage observer in the native API front end."""
import argparse
from bench_frames import require
from bench_plan import HERE
from guarded_overlay import replace
from merge_xr import ROOT

ADAPTERS = ('GrassMaterial.inc','GrassSurvey.h','GrassFixed.h','GrassFixed.inc','GrassBinding.inc','GrassQueries.inc','GrassNative.inc')


def instrument(before):
    source = replace(before, '#include <chrono>', '''#include <chrono>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include "GrassSurvey.h"''')
    source = replace(source, '#include "SceneFront.inc"', '#include "SceneFront.inc"\n#include "GrassNative.inc"')
    source = replace(source, '    geometry::dispatch(*this, PrimitiveType,', '    nativegrass::dispatch(*this, PrimitiveType,')
    source = replace(source, '    m_uiApiFrame++;', '    m_uiApiFrame++;\n    nativegrass::begin(*this);')
    if before.count('\n') > 1000:
        source = source.replace('\n\n','\n', source.count('\n')-before.count('\n')+1)
        require(source.count('\n') < before.count('\n'), 'oversize patch')
    return source


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--no-observer',action='store_true',help='restore the exact pre-survey front end for timing')
    off = parser.parse_args().no_observer
    directory = ROOT/'fork/src/RHI/Vulkan'
    front = directory/'VkFront.cpp'
    backup = ROOT/'VkFront.pre-survey'
    require(front.resolve() == front and (directory/'GeometryFront.inc').is_file(), 'private overlay required')
    source = front.read_text()
    if not backup.exists():
        instrument(source)
        with backup.open('x') as out:
            out.write(source)
    base = backup.read_text()
    after = instrument(base)
    require(source in (after,base), 'different private build')
    for name in ADAPTERS:
        f = directory/name
        require(f.resolve() == f, 'unexpected symlink')
        content = (HERE/name).read_bytes()
        if name == 'GrassSurvey.h':
            content += b'\n#include <cstdio>\n#include "GrassFixed.h"\n'
        if not f.is_file() or f.read_bytes() != content:
            f.write_bytes(content)
    target = base if off else after
    if target != source:
        front.write_text(target)


if __name__ == '__main__':
    main()
