#!/usr/bin/env python3
"""Stage a private instrumented probe in a fresh directory. Never install the output."""

import argparse
from pathlib import Path
import struct

import foliage_package as package


TOOLS = Path(__file__).resolve().parent
PROJECT = TOOLS.parents[1]


def constants(source, *, coverage=False):
    if package.digest(source) != package.STOCK:
        raise ValueError('unknown shader package')
    inputs = [('Source', source)]
    if not coverage:
        inputs.append(('Trial', package.build(source, set(package.EXPECTED))))
    lines = []
    for suffix, data in inputs:
        programs = {field.split(b'\0', 1)[0].decode('ascii'): blob for field, blob in package.programs(data)}
        for name, prefix in [(package.GRASS, 'grass'), (package.LEAF, 'leaf')]:
            code = programs[name]
            words = struct.unpack(f'<{len(code)//4}I', code)
            values = ','.join(f'0x{x:08x}' for x in words)
            lines.append(f'static constexpr DWORD {prefix}{suffix}[] = {{{values}}};')
    return '\n'.join(lines) + '\n'


def instrument(source, *, coverage=False):
    """Wrap the two normal draw paths only, preserving nested hook forwarding."""
    name = 'coverage' if coverage else 'cycle'
    header = 'FoliageCoverage.h' if coverage else 'FoliageCycle.h'
    args = 'device, type, start, count, draw, part' if coverage else 'device, draw'
    for token, extra in [
        ('#include <cstdio>', '\n#include <cstring>'),
        ('LogFn g_log = nullptr;', f'\n#include "{header}"'),
        ('g_imageSpace(renderer, target, argument);', f'\n\t{name}::Advance();'),
    ]:
        if source.count(token) != 1:
            raise ValueError(f'expected one insertion point for {token}')
        source = source.replace(token, token + extra)
    for method in ['DrawIndexedPrimitive', 'DrawPrimitive']:
        token = f'return frame.Original<{method}Fn>'
        if source.count(token) != 1:
            raise ValueError(f'expected one {method} forwarding site')
        start = source.index(token)
        end = source.index(';', start) + 1
        wrapper = ('auto draw = [&]() { ' + source[start:end] + ' };\n'
                   f'\treturn frame.level ? draw() : {name}::Route({args});')
        if coverage:
            call = source[start:end]
            if not call.endswith(', start, count);'):
                raise ValueError(f'unknown {method} arguments')
            part = call.removesuffix(', start, count);') + ', start + offset, amount);'
            wrapper = 'auto part = [&](UINT offset, UINT amount) { ' + part + ' };\n\t' + wrapper
        source = source[:start] + wrapper + source[end:]
    return source


def stage(folder, output, *, coverage=False):
    header = 'FoliageCoverage.h' if coverage else 'FoliageCycle.h'
    words = constants((folder / package.PACKAGE).read_bytes(), coverage=coverage)
    probe = instrument((PROJECT / 'plugin/src/UnroutedDrawProbe.cpp').read_text(), coverage=coverage)
    output.mkdir()
    (output / 'FoliageWords.h').write_text(words)
    (output / header).write_bytes((TOOLS / header).read_bytes())
    if coverage:
        (output / 'FoliageParts.h').write_bytes((TOOLS / 'FoliageParts.h').read_bytes())
    (output / 'UnroutedDrawProbe.cpp').write_text(probe)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--coverage', action='store_true')
    args = parser.parse_args()
    stage(args.source, args.output, coverage=args.coverage)
