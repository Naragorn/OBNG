#!/usr/bin/env python3
"""Resolve the reviewed fork/upstream pair in a disposable Linux archive."""

from pathlib import Path
import re
import subprocess
import sys
import tarfile

from bench_overlay import POINTS, compiler_fix
from bench_plan import PROJECT, HERE

UPSTREAM = '4b5297a474e3f48083fb0e938f528284327e5999'
FORK = 'bb00a7d295f86ac406abb7b3680ed41965ed2f46'
ROOT = PROJECT/'build-engine/xr31'
CONFLICTS = {
    'CMakeLists.txt': ['vulkan'],
    'src/FpsUnlock.cpp': ['commands', 'clock'],
    'src/OBSE/EventManager.cpp': ['upstream'],
    'src/Oblivion/AI/PlayerCharacter.cpp': ['both'],
    'src/Oblivion/Misc/Main.cpp': ['upstream'],
    'src/TESShared/FaceGen/BSFaceGenModel.cpp': ['upstream'],
    'src/TESShared/Renderer.cpp': ['both'],
}
BLOCK = re.compile(r'^<<<<<<< [^\n]*\n(.*?)^=======\n(.*?)^>>>>>>> [^\n]*\n', re.S | re.M)


def resolve(text, choices):
    if len(BLOCK.findall(text)) != len(choices):
        raise ValueError('conflict shape changed')
    actions = iter(choices)

    def combine(m):
        vr, new = m.groups()
        action = next(actions)
        if action == 'both':
            return vr+new
        if action == 'vulkan':
            return new.replace('/shaderc/include)', '/shaderc/include ${TP}/openxr/include)')
        if action == 'commands':
            return new.replace('CloseMenus,', 'CloseMenus, KeepRunning <0|1>,')
        if action == 'clock':
            return vr.replace('fprintf(', 'AsyncPrintf(')
        if action == 'upstream':
            return new
        raise ValueError(action)
    return BLOCK.sub(combine, text)


def archive(root, repo):
    command = ['git', '-C', str(repo)]
    result = subprocess.run(command+['merge-tree', '--write-tree', FORK, UPSTREAM],
                            text=True, stdout=subprocess.PIPE)
    if result.returncode != 1:
        raise ValueError('expected reviewed merge conflicts')
    files = set(re.findall(r'^CONFLICT .* in (.*)$', result.stdout, re.M))
    if files != CONFLICTS.keys():
        raise ValueError(files)
    tree = result.stdout.splitlines()[0]
    root.mkdir(parents=True)
    with subprocess.Popen(command+['archive', tree], stdout=subprocess.PIPE) as proc:
        with tarfile.open(fileobj=proc.stdout, mode='r|') as src:
            src.extractall(root, filter='data')
        if proc.wait():
            raise ValueError('git archive failed')
    for file, choices in CONFLICTS.items():
        path = root/file
        path.write_text(resolve(path.read_text(), choices))
    print('Resolved', FORK, UPSTREAM)


def instrument(root):
    compiler_fix(root)
    file = 'src/FpsUnlock.cpp'
    lines = (root/file).read_text().splitlines()
    def before(prefix):
        return next(i+1 for i, line in enumerate(lines) if line.startswith(prefix))
    inserts = {
        file: [(before('static int s_bHarnessInWorld;'), POINTS[file][1][116]),
               (before('void FpsUnlock::FrameStats(')+2, POINTS[file][1][186])],
        'src/RHI/Vulkan/VkProfile.cpp': [(300, '    if (m_bProfile) BenchWrite("present.bin", m_uiPresents);')],
        'tests/vr/standin-runtime/StandInRuntime.cpp': [(524, '        BenchWrite("stereo.bin", g.shown);')],
    }
    for file, edits in inserts.items():
        path = root/file
        lines = path.read_text().splitlines(keepends=True)
        if file.endswith('VkProfile.cpp'):
            if lines[218].strip() != 's.frame = m_uiPresents;':
                raise ValueError('check non-closing XR submit')
            lines[218] = '    s.frame = m_uiPresents + (bEndsFrame ? 0 : 1);\n'
        for index, code in reversed(edits):
            lines.insert(index-1, code+'\n')
        path.write_text('#include "BenchTrace.h"\n'+''.join(lines))
        (path.parent/'BenchTrace.h').write_bytes((HERE/'BenchTrace.h').read_bytes())


if __name__ == '__main__':
    source = ROOT/'fork'
    if source.resolve() != source:
        sys.exit('use a private directory')
    archive(source, PROJECT/'build-engine/native30/source.git')
    instrument(source)
