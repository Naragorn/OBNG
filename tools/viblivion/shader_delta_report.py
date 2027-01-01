#!/usr/bin/env python3
"""Compare archived vegetation modules by renderer cache key, including rejected output."""
import argparse
import csv
from pathlib import Path
import re
import sys

from bench_frames import require
from merge_xr import ROOT
from shader_modes import DUAL, check_depth, disassembled, original_lines


def cache_keys(lines):
    expected = {f'GRASS200{i}.pso' for i in range(2,6)} | {'STLEAF2000.pso','STLEAF2001.pso'}
    keys, used = {}, set()
    for line in lines:
        columns = line.split()
        require(len(columns) == 4 and columns[0] in expected and columns[0] not in keys, 'unknown or duplicate program')
        name, *ids = columns
        for key in ids:
            require(re.fullmatch('[a-f0-9]{32}',key) and key not in used, 'invalid or repeated cache key')
            used.add(key)
        keys[name] = ids
    require(set(keys) == expected, 'missing cache keys')
    return keys


def cache(name):
    run = ROOT/'runs'/name
    folder = run/'bin/VkShaderCache'
    require(run.name == name and run.parent == ROOT/'runs' and folder.resolve() == folder, 'invalid shader folder')
    return folder


def module(folder, key):
    path = folder/(key+'.spv')
    require(path.is_file() and not path.is_symlink(), 'missing private shader '+path.name)
    return path


def rows(keys, first, second):
    before, after = cache(first), cache(second)
    for name,(ref,bare,fixed) in keys.items():
        paths = (module(before,ref), module(before,bare), module(after,fixed))
        require(paths[0].read_bytes() == module(after,ref).read_bytes(), 'different reference shader')
        reference, old, updated = map(disassembled, paths)
        require(not any(DUAL in line for line in reference), 'modified reference')
        require(not any('DepthReplacing' in line for line in old), 'expected bare mode')
        check_depth(updated)
        retained = int(original_lines(old) == reference)
        counts = [sum(line.strip().startswith('OpStore ') for line in data) for data in (reference,old,updated)]
        yield [first,second,name,*(p.stat().st_size for p in paths),*counts,retained]


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('keys',type=Path)
    parser.add_argument('first')
    parser.add_argument('second')
    args = parser.parse_args()
    records = list(rows(cache_keys(args.keys.read_text().splitlines()),args.first,args.second))
    out = csv.writer(sys.stdout,lineterminator='\n')
    out.writerow(('first,second,program,ref_bytes,bare_bytes,dual_bytes,ref_stores,bare_stores,dual_stores,'
                  'bare_identical_except_mode').split(','))
    out.writerows(records)
