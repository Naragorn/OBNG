#!/usr/bin/env python3
"""Add timing points to a fresh, private git archive of vr-openxr on Linux."""

import argparse
import hashlib
from pathlib import Path

from combat_probe import REVISION, checked_source

# Fail closed on any fork drift. Source stays in the ignored build directory.
POINTS = {
    'src/FpsUnlock.cpp': (
        '6ab232ce26f0b6ff2c581e8697a247133afe3c3ddeeac4626e2c5bfa3aeaf5e0',
        {116: '#include "Oblivion/AI/CombatController.h"',
         186: '    BenchWrite("game.bin", !s_bHarnessInWorld ? 0 : Interface::GetMenuMode() ? 2 : 1,\n'
              '               CombatController::GetPCTargetCount(), CombatController::GetCombatantCount());'}),
    'src/RHI/Vulkan/VkProfile.cpp': (
        'f43d605229263178ee706147198a024101b84a5b9b015304e82e6b1ef325361e',
        {189: '    if (m_bProfile) BenchWrite("present.bin", m_uiPresents);'}),
    'tests/vr/standin-runtime/StandInRuntime.cpp': (
        'e9a473bee49d72f6f4f3f80f79f66e54422d25cd479d1034f043e19f1d4babfa',
        {524: '        BenchWrite("stereo.bin", g.shown);'}),
}


def attribute_submits(lines):
    # W_Present increments m_uiPresents on entry. The XR copy and scene
    # submit happen before that increment, the closing submit after it.
    index = 152
    if lines[index].strip() != 's.frame = m_uiPresents;':
        raise ValueError('unexpected Vulkan profile point')
    lines[index] = '    s.frame = m_uiPresents + (bEndsFrame ? 0 : 1);\n'


def compiler_fix(root):
    # Reuse the combat probe's hash-guarded, overlap-safe argument shift.
    name = 'TESShared/TESScriptCompiler.cpp'
    path = root/'src'/name
    if path.resolve() != path or path.stat().st_nlink != 1:
        raise ValueError('not a private compiler source')
    path.write_text(checked_source(path.read_bytes(), name))


def prepare(folder):
    root = folder.resolve(strict=True)
    workspace = Path(__file__).resolve().parents[2]
    if not root.is_relative_to(workspace) or any((p/'.git').exists() for p in (root, *root.parents)
                                                  if p.is_relative_to(workspace) and p != workspace):
        raise ValueError('use a disposable archive in the OBNG workspace')
    pending = {}
    for rel, (digest, insertions) in POINTS.items():
        path = root/rel
        if path.resolve() != path or path.stat().st_nlink != 1:
            raise ValueError(f'not a private file: {rel}')
        raw = path.read_bytes()
        if hashlib.sha256(raw).hexdigest() != digest:
            raise ValueError(f'{rel} does not match {REVISION}')
        lines = raw.decode().splitlines(keepends=True)
        if path.name == 'VkProfile.cpp':
            attribute_submits(lines)
        for before, text in sorted(insertions.items(), reverse=True):
            lines.insert(before-1, text+'\n')
        pending[path] = '#include "BenchTrace.h"\n' + ''.join(lines)
    compiler_fix(root)
    header = Path(__file__).with_name('BenchTrace.h')
    for path in pending:
        with (path.parent/header.name).open('xb') as f:
            f.write(header.read_bytes())
    for path, text in pending.items():
        path.write_text(text)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path)
    prepare(parser.parse_args().archive)
