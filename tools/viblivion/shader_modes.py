#!/usr/bin/env python3
"""Check the execution modes in the private SPIR-V cache after a replay."""
import argparse
import re
import subprocess

from bench_frames import require
from merge_xr import ROOT

QUAD = 'SPV_KHR_quad_control'
DUAL = 'SPV_AMD_shader_early_and_late_fragment_tests'


def disassembled(path):
    return subprocess.check_output(['spirv-dis','--raw-id',str(path)],text=True).splitlines()


def check_quad(lines):
    votes = [i for i,line in enumerate(lines) if 'OpGroupNonUniformQuadAnyKHR' in line]
    require(len(votes) == 1, 'expected one group decision')
    for mode in ('QuadDerivativesKHR','RequireFullQuadsKHR'):
        require(sum(line.endswith(' '+mode) for line in lines) == 1, 'missing '+mode)
    before, after = [sum('OpImageSample' in line for line in group)
                     for group in (lines[:votes[0]],lines[votes[0]:])]
    require(before == 1 and any('OpKill' in line for line in lines[votes[0]:]), 'unexpected fetch or kill order')
    return after


def original_lines(lines):
    entries = [m[1] for line in lines if (m := re.match(r'\s*OpEntryPoint Fragment (%\d+) ',line))]
    require(len(entries) == 1, 'expected one fragment entry point')
    declarations = [f'OpExtension "{DUAL}"',f'OpExecutionMode {entries[0]} EarlyAndLateFragmentTestsAMD']
    for decl in declarations:
        require(sum(line.strip() == decl for line in lines) == 1, 'missing or repeated '+decl)
    require(not any(line.endswith(' EarlyFragmentTests') for line in lines), 'unconditional early tests')
    return [line for line in lines if line.strip() not in declarations]


def check_depth(lines):
    original_lines(lines)
    entries = [m[1] for line in lines if (m := re.match(r'\s*OpEntryPoint Fragment (%\d+) ',line))]
    for mode in ('DepthReplacing','DepthUnchanged'):
        token = f'OpExecutionMode {entries[0]} {mode}'
        require(sum(line.strip() == token for line in lines) == 1, 'missing '+mode)
    outputs = [m[1] for line in lines if (m := re.fullmatch(r'\s*OpDecorate (%\d+) BuiltIn FragDepth',line))]
    require(len(outputs) == 1, 'expected one depth output')
    stores = [i for i,line in enumerate(lines) if line.strip().startswith('OpStore '+outputs[0]+' ')]
    require(len(stores) == 1 and any('OpKill' in line for line in lines[:stores[0]]), 'missing post-test depth')


def check(run, extension, bare=False):
    cache = run/'bin/VkShaderCache'
    require(cache.resolve() == cache, 'unexpected cache link')
    files = list(cache.glob('*.spv'))
    selected = [p for p in files if extension.encode() in p.read_bytes()]
    results = []
    for path in selected:
        subprocess.run(['spirv-val','--target-env','vulkan1.2',str(path)],check=True)
        lines = disassembled(path)
        if extension == QUAD:
            results.append(check_quad(lines))
        elif not bare:
            check_depth(lines)
            results.append(path.name)
        else:
            expected = original_lines(lines)
            # OpExtension contains one opcode and a padded, NUL-terminated
            # string. OpExecutionMode here has exactly three words.
            size = path.stat().st_size - 16 - ((len(extension)+4)//4)*4
            matches = [p for p in files if p.stat().st_size == size and disassembled(p) == expected]
            require(len(matches) == 1, 'no unique original for '+path.name)
            results.append(matches[0].name)
    if extension == QUAD:
        require(sorted(results) == [0,2,2,4], 'unexpected quad shader set')
    else:
        require(len(results) == len(set(results)) == 6, 'expected six pairs')
    return results


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('mode', choices=('dual','quad','bare'))
    parser.add_argument('names',nargs='+')
    args = parser.parse_args()
    for name in args.names:
        run = ROOT/'runs'/name
        require(run.name == name and run.resolve() == run and run.parent == ROOT/'runs','invalid run')
        print(name, check(run, QUAD if args.mode == 'quad' else DUAL, args.mode == 'bare'))
