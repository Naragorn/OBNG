"""Build a local timing probe from the already built Linux fork. Never run post-build or deploy."""

import argparse
import hashlib
import shlex
import subprocess
from pathlib import Path

REVISION = 'bb00a7d295f86ac406abb7b3680ed41965ed2f46'
PROCESS = 'Oblivion/AI/HighProcess.cpp'
SOURCES = {
    'FpsUnlock.cpp': '6ab232ce26f0b6ff2c581e8697a247133afe3c3ddeeac4626e2c5bfa3aeaf5e0',
    'TESShared/TESScriptCompiler.cpp': 'e466da07fc5f58f26edb4a34a4b3397ddb135bf7599380e6412b5ea53f3a4452',
    PROCESS: 'e1912ff212ff70c68173f353279540226197746d116eba5c8eb0c19d7ef5b0c7',
}


def checked_source(data, name, *, detection=False):
    if hashlib.sha256(data).hexdigest() != SOURCES[name]:
        raise ValueError(f'Check the instrumentation against the changed {name} first')
    lines = data.decode().splitlines(keepends=True)
    if name == 'FpsUnlock.cpp':
        if detection:
            lines[482] += '    if (!aiMark) detection_probe::Step(s_aiMarks[0] * 1000ULL / s_kFreq.QuadPart);\n'
        lines[115] = '#include "Oblivion/AI/CombatController.h"\n' + lines[115]
        lines[200] = lines[200].replace('in_world', 'in_world,pc,total')
        lines[205] = lines[205].replace('%d\\n', '%d,%d,%d\\n')
        lines[207] = lines[207].replace(
            ');', ', CombatController::GetPCTargetCount(), CombatController::GetCombatantCount());'
        )
    elif name == PROCESS:
        if detection:
            lines[503] = '__attribute__((noinline)) ' + lines[503]
            lines[512] = (
                '    detection_probe::Observe(__builtin_return_address(0), this, apActor, pDetectedActorList, pState);\n'
                + lines[512]
            )
    else:
        # Removing the command prefix shifts the arguments inside the same buffer.
        lines[514] = (
            '        memmove(pNewLine->pLine, pNewLine->pLine + pNewLine->uiOffset, '
            'pNewLine->uiSize - pNewLine->uiOffset + 1);\n'
        )
    return ''.join(lines)


def compile_args(command, out):
    args = shlex.split(command)
    flags = args[: args.index('-MD')]
    return [*flags, '-o', out, '-c', '-x', 'c++', '-'], args[args.index('-o') + 1]


def link_args(command, replacements, out):
    args = shlex.split(command.split(' && ')[1])
    output = args.index('-o') + 1
    if args[output] != 'Oblivion':
        raise ValueError('unexpected link target')
    args[output] = out
    for obj, new in replacements.items():
        if args.count(obj) != 1:
            raise ValueError(f'expected one link input for {obj}')
        args[args.index(obj)] = new
    for i in range(len(args) - 2, -1, -1):
        if args[i] == '-Xlinker' and args[i + 1].startswith('--dependency-file='):
            del args[i : i + 2]
    return args


def build(*, detection=False):
    repo = Path(__file__).resolve().parents[2]
    fork = repo.parent / 'viblivion'
    root = fork / 'build/linux'
    work = repo / 'artifacts/combat'
    work.mkdir(parents=True, exist_ok=True)
    if subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=fork, text=True).strip() != REVISION:
        raise ValueError(f'Expected Viblivion {REVISION}')
    commands = subprocess.check_output(['ninja', '-t', 'commands', 'Oblivion'], cwd=root, text=True).splitlines()
    replacements = {}
    for name in SOURCES:
        if name == PROCESS and not detection:
            continue
        src = fork / 'src' / name
        code = checked_source(src.read_bytes(), name, detection=detection)
        (cmd,) = (c for c in commands if c.endswith(f' -c {src}'))
        obj = work / (src.stem + '.o')
        args, original = compile_args(cmd, str(obj))
        if '/' in name:
            args[1:1] = ['-I', str(src.parent)]
        if detection and name in (PROCESS, 'FpsUnlock.cpp'):
            args[1:1] = ['-I', str(repo / 'src'), '-include', str(repo / 'tools/viblivion/DetectionProbe.h')]
        subprocess.run(args, cwd=root, input=code, text=True, check=True)
        replacements[original] = str(obj)
    exe = work / ('OblivionDetection' if detection else 'OblivionProbe')
    subprocess.run(link_args(commands[-1], replacements, str(exe)), cwd=root, check=True)
    print(exe)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--detection', action='store_true', help='measure original detection-list lookups')
    build(detection=parser.parse_args().detection)
