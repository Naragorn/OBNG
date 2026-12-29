#!/usr/bin/env python3
"""Stage a private instrumented probe in a fresh directory. Never install the output."""

import argparse
from pathlib import Path
import struct

import foliage_package as package


TOOLS = Path(__file__).resolve().parent
PROJECT = TOOLS.parents[1]


def constants(source):
    changed = package.build(source, set(package.EXPECTED))
    lines = []
    for suffix, data in [('Source', source), ('Trial', changed)]:
        programs = {field.split(b'\0', 1)[0].decode('ascii'): blob for field, blob in package.programs(data)}
        for name, prefix in [(package.GRASS, 'grass'), (package.LEAF, 'leaf')]:
            code = programs[name]
            words = struct.unpack(f'<{len(code)//4}I', code)
            values = ','.join(f'0x{x:08x}' for x in words)
            lines.append(f'static constexpr DWORD {prefix}{suffix}[] = {{{values}}};')
    return '\n'.join(lines) + '\n'


def instrument(source):
    """Wrap the two normal draw paths only, preserving nested hook forwarding."""
    for token, extra in [
        ('#include <cstdio>', '\n#include <cstring>'),
        ('LogFn g_log = nullptr;', '\n#include "FoliageCycle.h"'),
        ('g_imageSpace(renderer, target, argument);', '\n\tcycle::Advance();'),
    ]:
        if source.count(token) != 1:
            raise ValueError(f'expected one insertion point for {token}')
        source = source.replace(token, token + extra)
    for name in ['DrawIndexedPrimitive', 'DrawPrimitive']:
        token = f'return frame.Original<{name}Fn>'
        if source.count(token) != 1:
            raise ValueError(f'expected one {name} forwarding site')
        start = source.index(token)
        end = source.index(';', start) + 1
        wrapper = ('auto draw = [&]() { ' + source[start:end] + ' };\n'
                   '\treturn frame.level ? draw() : cycle::Route(device, draw);')
        source = source[:start] + wrapper + source[end:]
    return source


def script(text):
    for before, after in [('wait 24\n', 'wait 80\n'), ('wait 12\n', 'wait 18\n')]:
        if text.count(before) != 1:
            raise ValueError(f'expected one {before.strip()}')
        text = text.replace(before, after)
    return text.replace('CaptureSeconds=56', 'CaptureSeconds=96')


def stage(folder, output):
    words = constants((folder / package.PACKAGE).read_bytes())
    probe = instrument((PROJECT / 'plugin/src/UnroutedDrawProbe.cpp').read_text())
    output.mkdir()
    (output / 'FoliageWords.h').write_text(words)
    (output / 'FoliageCycle.h').write_bytes((TOOLS / 'FoliageCycle.h').read_bytes())
    (output / 'UnroutedDrawProbe.cpp').write_text(probe)
    for mode in ('flat', 'vr'):
        text = (TOOLS.parent / 'hand-scripts' / f'obng-foliage-{mode}.txt').read_text()
        (output / f'cycle-{mode}.txt').write_text(script(text))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    stage(args.source, args.output)
