"""Build a local timing probe from the already built Linux fork. Never run post-build or deploy."""

import argparse
import hashlib
import shlex
import subprocess
from pathlib import Path

REVISION = 'bb00a7d295f86ac406abb7b3680ed41965ed2f46'
PROCESS = 'Oblivion/AI/HighProcess.cpp'
POSIX = 'Port/Posix/Win32Posix.cpp'
ANIMATION = 'Gamebryo2.0/CORELIBS/NiMain/NiTimeController.cpp'
NIMAIN = 'Gamebryo2.0/CORELIBS/NiMain/'
SCENE_SOURCE = {
    NIMAIN + 'NiNode.cpp': '4b54129d959ff39e635298764658100f9702acc4a4a867f1731373583cf4c548',
    NIMAIN + 'Win32/NiAVObject_Win32.cpp': '03e9325086fd5673e5f1331a25f113f0dbd82b72c310679c5148a53282e84542',
    NIMAIN + 'NiSkinInstance.cpp': '186b6af3d6892a5969ece555bde789cbadce31b5b07c1c947126f17e91ab5e7e',
}
SCENE_POINTS = {
    'TESShared/Animation.cpp': [(1882, 'sceneprobe::Root scopedSkeleton;')],
    NIMAIN + 'Win32/NiAVObject_Win32.cpp': [
        (11, 'if (sceneprobe::Active()) sceneprobe::World(GetControllers() != nullptr, !!m_spCollisionObject);')
    ],
    NIMAIN + 'NiNode.cpp': [(449, 'if (sceneprobe::Active()) sceneprobe::data.Up(this);')],
    NIMAIN + 'NiSkinInstance.cpp': [
        (30, 'sceneprobe::Skin scopedModel;'),
        (36, 'if (sceneprobe::Active()) sceneprobe::data.totals.bones += uiBones;'),
    ],
    'Oblivion/AI/MiddleHighProcess.cpp': [
        (2243, 'sceneprobe::Target(peventlist, apTarget == pPlayer);'),
        (2271, 'sceneprobe::Seed(false, pevent, apActor, apTarget);'),
    ],
    PROCESS: [(10801, 'sceneprobe::Seed(true, pevent, pPlayer, pCombatant);')],
    'Oblivion/AI/SpectatorPackage.cpp': [(-1, '#include "SceneReport.h"')],
    'FpsUnlock.cpp': [(483, 'if (!aiMark) sceneprobe::Step(s_aiMarks[0]);')],
}
SCOPES = {
    PROCESS: {10739: 'detect', 10531: 'pair', 1612: 'enter', 10341: 'react', 1174: 'insert', 504: 'lookup'},
    'Oblivion/AI/MiddleHighProcess.cpp': {2152: 'middle'},
    'Oblivion/AI/Actor.cpp': {13962: 'level', 5217: 'start', 12085: 'help', 14528: 'los'},
    'Oblivion/AI/CombatController.cpp': {4723: 'highest', 6025: 'periodic'},
    'Oblivion/AI/SpectatorPackage.cpp': {
        767: 'events',
        169: 'active',
        660: 'join',
        714: 'member',
        641: 'bad',
        864: 'team',
        529: 'remove',
    },
}
SCOPE_SOURCE = {
    'Oblivion/AI/Actor.cpp': '734dbc68f2ec58a2b88daca9aa1bfc84881fc9bb42d70de2800fd365a96f404f',
    'Oblivion/AI/MiddleHighProcess.cpp': '5287f7cb74f9877fd9daa27dea1f3a557e7393a65863c3ed5f1f65fca597b407',
}
ANIM_SOURCE = {ANIMATION: '693052019652a2fabf12a8b7dac0ca8b15bb6768716583b43c2633b9a918af24'}
POINTS = {
    'Oblivion/AI/ProcessLists.cpp': {573: 'process', 3814: 'high'},
    'Oblivion/AI/CombatController.cpp': {1112: 'combat', 1695: 'ally', 6025: 'periodic'},
    'Oblivion/AI/SpectatorPackage.cpp': {169: 'active', 767: 'events', 864: 'team'},
    'TESShared/Animation.cpp': {1879: 'skeleton'},
    'TESShared/TES.cpp': {2215: 'anim', 3051: 'scripts'},
    PROCESS: {10531: 'pair', 10739: 'detect'},
}
EXTRA = {
    POSIX: 'feef22af7419042b305c9cafac6a18c3dc75bb97ada8e5fa1941abc6b89bcf4f',
    'Oblivion/AI/ProcessLists.cpp': 'c348faaf6bfeb835826db32d86ae2979a5ab9d3df12ca7865a9a46e2e1b1a28b',
    'Oblivion/AI/CombatController.cpp': '5c1131bf2f1b9a6d08659ee4dd684acb1d1483d2b38d63e829b0ec4a60902a06',
    'Oblivion/AI/SpectatorPackage.cpp': 'b02f0107bea47f36307858fc5ba3924ecddd2c250f64af3ca2366ec13bfe1f4c',
    'TESShared/Animation.cpp': 'daa4fbbc360268a265a273750f765b89b9e317b249bb3efc892662afee93c7ae',
    'TESShared/TES.cpp': '3b30dde429850f67760f1ff6de98f085098ec6dcdbe8037ce8abd21942d0b288',
}
SOURCES = {
    'FpsUnlock.cpp': '6ab232ce26f0b6ff2c581e8697a247133afe3c3ddeeac4626e2c5bfa3aeaf5e0',
    'TESShared/TESScriptCompiler.cpp': 'e466da07fc5f58f26edb4a34a4b3397ddb135bf7599380e6412b5ea53f3a4452',
    PROCESS: 'e1912ff212ff70c68173f353279540226197746d116eba5c8eb0c19d7ef5b0c7',
}


def add_cache(lines, name, game):
    # One-based locations in the hash-checked input. Never write into the checkout.
    if name == 'FpsUnlock.cpp':
        lines[72] += 'SettingT<INISettingCollection> iDetectionCache("iDetectionCache:General", 0);\n'
        report = 'false' if game else 'true'
        lines[477] += f'    if (!aiMark) dc64::Step(iDetectionCache.uValue.i, {report});\n'
    elif name == PROCESS:
        lines[504] += '    return dc64::Lookup(this, apActor, pDetectedActorList, [&]() -> DetectionState* {\n'
        lines[512] += '    });\n'
        lines[10739] += '    dc64::Scope detectionPass(this);\n'
        # Remove, insert, copy, link resolution, load, destruction.
        for at in (519, 1178, 1648, 1962, 4600, 7782):
            lines[at - 1] += '    dc64::Invalidate();\n'


def add_trial(lines, name):
    if name == 'FpsUnlock.cpp':
        lines[72] += 'void ObngTrialStep(unsigned long long);\n'
        # Win32Posix.cpp uses 100 ns ticks. Keep the timer intact across long uptimes.
        lines[482] += '    if (!aiMark) ObngTrialStep(s_aiMarks[0]);\n'
    elif name.endswith('/MiddleHighProcess.cpp'):
        lines[2242] += '        extern void ObngTrialJoin(SpectatorEvent*, Actor*, bool);\n'
        lines[2251] = '                ObngTrialJoin(pevent, apActor, abIsAggressor);\n'
    elif name.endswith('/SpectatorPackage.cpp'):
        lines[779] = '        extern bool ObngTrialActive(SpectatorEvent*);\n        if (!ObngTrialActive(pevent))\n'
        lines.append('\n#include "NativeEventTrial.h"\n')


def add_stop(lines, name, game):
    if name == 'FpsUnlock.cpp':
        lines[72] += (
            f'SettingT<INISettingCollection> iCombatStop("iCombatStop:General", {int(game)});\n'
            'void ObngStopStep(int, unsigned long long);\n'
        )
        if game:
            # Main.cpp:2396 marks every frame, even when both profilers are disabled.
            lines[477] += '    if (!aiMark) ObngStopStep(iCombatStop.uValue.i, 0);\n'
        else:
            lines[482] += (
                '    if (!aiMark) ObngStopStep(iCombatStop.uValue.i, s_aiMarks[0] * 1000000ULL / s_kFreq.QuadPart);\n'
            )
    elif name.endswith('/Actor.cpp'):
        lines[3140] = (
            '    extern BSSimpleList<SpectatorEventActor*>* ObngStopBegin(AllSpectatorEvents&, Actor*);\n'
            '    auto* pallies = ObngStopBegin(SpectatorEventsRunning, this);\n'
        )
        if not game:
            # Keep the original inner loop in the timing arms. Pay the
            # observer cost per removal only during differential checks.
            original = ''.join(lines[3142:3154]).lstrip()
            lines[3141] += (
                '    extern void ObngStopObserve(CombatController*, Actor*);\n    extern bool ObngStopChecking();\n'
            )
            lines[3142] = '    if (pallies && ObngStopChecking())\n'
            lines[3149] = (
                '                ObngStopObserve(((Actor*)pspectator->pActor)->GetCombatController(), this);\n'
            )
            lines[3153] += '    else ' + original + '    extern void ObngStopEnd();\n    ObngStopEnd();\n'
    elif name.endswith('/SpectatorPackage.cpp'):
        if game:
            lines.append('\n#define OBNG_STOP_GAME 1\n')
        lines.append('\n#include "NativeCombatStop.h"\n')


def add_lookup(lines, name):
    if name == 'FpsUnlock.cpp':
        lines[72] += (
            'SettingT<INISettingCollection> iCombatLookup("iCombatLookup:General", 0);\n'
            'int ObngLookupMode() { return iCombatLookup.uValue.i; }\n'
            'void ObngLookupStep(unsigned long long);\n'
        )
        lines[482] += '    if (!aiMark) ObngLookupStep(s_aiMarks[0] * 1000000ULL / s_kFreq.QuadPart);\n'
    elif name.endswith('/SpectatorPackage.cpp'):
        lines[765] += '#include "NativeCombatLookup.h"\n'
        lines[767] += '    oblookup::Scope scope(aetype == 12, apActor);\n'
        lines[779] = (
            '        const auto choice = oblookup::Inspect(pevent, apActor);\n'
            '        if (choice == oblookup::lk::Decision::Hit) { pretList->AddHead(pevent); continue; }\n'
            '        if (choice == oblookup::lk::Decision::Miss) continue;\n'
            '        if (choice == oblookup::lk::Decision::Inactive)\n'
        )


def add_scopes(lines, name):
    if name == 'FpsUnlock.cpp':
        lines[482] += '    if (!aiMark) obscope::Step();\n'
    tags = [tag for points in SCOPES.values() for tag in points.values()]
    for line, tag in SCOPES.get(name, {}).items():
        index = 1 + tags.index(tag)
        if lines[line].strip() != '{' or index >= 32 or tags[0] != 'detect':
            raise ValueError(f'bad scope at {name}:{line}')
        lines[line] += f'    obscope::Call scopedCall({index}, "{tag}");\n'


def add_breakdown(lines, name):
    if name == POSIX:
        lines[839] += '    obcost::Lock(__builtin_return_address(0));\n'
    elif name == 'FpsUnlock.cpp':
        lines[482] += '    if (!aiMark) obcost::Step(s_aiMarks[0] * 1000ULL / s_kFreq.QuadPart);\n'
    else:
        tags = [tag for points in POINTS.values() for tag in points.values()]
        for line, tag in POINTS.get(name, {}).items():
            if lines[line].strip() != '{' or tags.index(tag) >= 16:
                raise ValueError(f'bad scope at {name}:{line}')
            lines[line] += f'    obcost::Scope elapsedScope({tags.index(tag)}, "{tag}");\n'


def animation_source(lines, mode):
    # The five function-local statics are protected by one lock. Keep all controller
    # updates outside the two branches. Only the memoized tail runs twice in a check.
    declarations = ''.join(lines[111:116])
    shared = lines[158:258]
    local = [line for line in shared if 'ms_kCachedValuesLock.' not in line]
    prefix = '    auto perThread = [&](float fScaledTime) -> float {\n'
    prefix += declarations.replace('static ', 'static thread_local ') + ''.join(local) + '    };\n'
    if mode == 'check':
        prefix += '    animprobe::Measure watch;\n    auto locked = [&](float fScaledTime) -> float {\n'
        for i, method in ((0, 'Entered()'), (5, 'Left(true)'), (97, 'Left(false)')):
            shared[i] = '    watch.Start();\n' + shared[i] + f'    watch.{method};\n'
        tail = (
            '    };\n    const float original = locked(fScaledTime);\n'
            '    watch.Compare(original, perThread(fScaledTime));\n    return original;\n'
        )
    elif mode in ('alternate', 'reverse'):
        prefix += '    if (animprobe::localStep) return perThread(fScaledTime);\n'
        tail = ''
    else:
        raise ValueError('unknown animation mode')
    return ''.join(lines[:158]) + prefix + ''.join(shared) + tail + ''.join(lines[258:])


def add_allies(lines, name, game):
    if name == 'FpsUnlock.cpp':
        lines[72] += (
            'SettingT<INISettingCollection> iPeriodicAllies("iPeriodicAllies:General", 0);\n'
            'int ObngAllyMode() { return iPeriodicAllies.uValue.i; }\n'
        )
        if not game:
            lines[72] += 'void ObngAllyStep(unsigned long long);\n'
            lines[482] += '    if (!aiMark) ObngAllyStep(s_aiMarks[0] * 1000000ULL / s_kFreq.QuadPart);\n'
    elif name.endswith('/CombatController.cpp'):
        lines[6108] = (
            '        extern BSSimpleList<SpectatorEventActor*>* ObngPeriodicAllies(AllSpectatorEvents&, Actor*);\n'
            '        auto* phead = ObngPeriodicAllies(SpectatorEventsRunning, pActor);\n'
        )
    elif name.endswith('/SpectatorPackage.cpp'):
        if game:
            lines.append('\n#define OBNG_ALLIES_GAME 1\n')
        lines.append('\n#include "NativeAllies.h"\n')


def checked_source(
    data,
    name,
    *,
    detection=False,
    cache=False,
    game=False,
    breakdown=False,
    animation=None,
    allies=False,
    overlap=False,
    scoped=False,
    trial=False,
    lookup=False,
    stop=False,
    scene=False,
):
    if hashlib.sha256(data).hexdigest() != (SOURCES | EXTRA | ANIM_SOURCE | SCOPE_SOURCE | SCENE_SOURCE)[name]:
        raise ValueError(f'Check the instrumentation against the changed {name} first')
    lines = data.decode().splitlines(keepends=True)
    if animation and name == ANIMATION:
        return animation_source(lines, animation)
    if animation and name == 'FpsUnlock.cpp':
        alternate = 'false' if animation == 'check' else 'true'
        order = '<true>' if animation == 'reverse' else ''
        lines[482] += (
            f'    if (!aiMark) animprobe::Step{order}(s_aiMarks[0] * 1000000ULL / s_kFreq.QuadPart, {alternate});\n'
        )
    if overlap:
        if game or not allies:
            raise ValueError('synthetic overlap only belongs in an ally probe')
        if name.endswith('/SpectatorPackage.cpp'):
            lines.append('\n#define OBNG_ALLIES_OVERLAP 1\n')
    if allies:
        add_allies(lines, name, game)
    if cache and detection:
        raise ValueError('the lookup census needs the original walk')
    if cache:
        add_cache(lines, name, game)
    if breakdown:
        add_breakdown(lines, name)
    if scoped:
        add_scopes(lines, name)
    if lookup:
        add_lookup(lines, name)
    if stop:
        add_stop(lines, name, game)
    if trial:
        add_trial(lines, name)
    if scene:
        for line, statement in SCENE_POINTS.get(name, []):
            lines[line - 1 if line > 0 else -1] += f'\n    {statement}\n'
    if game or name in EXTRA or name in SCOPE_SOURCE or name in SCENE_SOURCE:
        return ''.join(lines)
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
        if (
            obj in {f'CMakeFiles/NiMain.dir/src/{name}.o' for name in ANIM_SOURCE | SCENE_SOURCE}
            and args.count('libNiMain.a') == 1
        ):
            args.insert(args.index('libNiMain.a'), new)
            continue
        if args.count(obj) != 1:
            raise ValueError(f'expected one link input for {obj}')
        args[args.index(obj)] = new
    for i in range(len(args) - 2, -1, -1):
        if args[i] == '-Xlinker' and args[i + 1].startswith('--dependency-file='):
            del args[i : i + 2]
    return args


def scene_inputs(scoped, scene, trial, allies):
    if scoped or scene:
        inputs = SOURCES | EXTRA | SCOPE_SOURCE | SCENE_SOURCE
        return {name: inputs[name] for name in (SCOPES if scoped else SCENE_POINTS)}
    if trial or allies:
        names = ('/MiddleHighProcess.cpp' if trial else '/CombatController.cpp', '/SpectatorPackage.cpp')
        return {k: v for k, v in (EXTRA | SCOPE_SOURCE).items() if k.endswith(names)}
    return {}


def build(
    *,
    detection=False,
    cache=False,
    game=False,
    breakdown=False,
    animation=None,
    allies=False,
    overlap=False,
    scoped=False,
    trial=False,
    lookup=False,
    stop=False,
    scene=False,
):
    repo = Path(__file__).resolve().parents[2]
    fork = repo.parent / 'viblivion'
    root = fork / 'build/linux'
    work = repo / 'artifacts/combat'
    work.mkdir(parents=True, exist_ok=True)
    if subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=fork, text=True).strip() != REVISION:
        raise ValueError(f'Expected Viblivion {REVISION}')
    commands = subprocess.check_output(['ninja', '-t', 'commands', 'Oblivion'], cwd=root, text=True).splitlines()
    replacements = {}
    extra = EXTRA if breakdown else ANIM_SOURCE if animation else scene_inputs(scoped, scene, trial, allies)
    if lookup:
        spectator = 'Oblivion/AI/SpectatorPackage.cpp'
        extra = {spectator: EXTRA[spectator]}
    if stop:
        extra = {k: v for k, v in (EXTRA | SCOPE_SOURCE).items() if k.endswith(('/Actor.cpp', '/SpectatorPackage.cpp'))}
    for name in SOURCES | extra:
        if (name == PROCESS and not (detection or cache or breakdown or scoped or scene)) or (
            game and name.startswith('TESShared/')
        ):
            continue
        src = fork / 'src' / name
        code = checked_source(
            src.read_bytes(),
            name,
            detection=detection,
            cache=cache,
            game=game,
            breakdown=breakdown,
            animation=animation,
            allies=allies,
            overlap=overlap,
            scoped=scoped,
            trial=trial,
            lookup=lookup,
            stop=stop,
            scene=scene,
        )
        (cmd,) = (c for c in commands if c.endswith(f' -c {src}'))
        obj = work / (src.stem + '.o')
        args, original = compile_args(cmd, str(obj))
        if '/' in name:
            args[1:1] = ['-I', str(src.parent)]
        if scene and name in SCENE_POINTS:
            headers = repo / 'tools/viblivion'
            args[1:1] = ['-I', str(repo / 'src'), '-I', str(headers), '-include', str(headers / 'CombatScene.h')]
        elif scoped and (name in SCOPES or name == 'FpsUnlock.cpp'):
            args[1:1] = ['-include', str(repo / 'tools/viblivion/CombatScope.h')]
        elif (allies or trial or lookup or stop) and name.endswith('/SpectatorPackage.cpp'):
            args[1:1] = ['-I', str(repo / 'src'), '-I', str(repo / 'tools/viblivion')]
        elif animation and name in (ANIMATION, 'FpsUnlock.cpp'):
            args[1:1] = ['-include', str(repo / 'tools/viblivion/CombatAnimation.h')]
        elif breakdown:
            args[1:1] = ['-include', str(repo / 'tools/viblivion/CombatBreakdown.h')]
        elif (detection or cache) and name in (PROCESS, 'FpsUnlock.cpp'):
            header = 'DetectionCache.h' if cache else 'DetectionProbe.h'
            args[1:1] = [
                '-I',
                str(repo / 'src'),
                '-include',
                str(repo / 'tools/viblivion' / header),
            ]
        subprocess.run(args, cwd=root, input=code, text=True, check=True)
        replacements[original] = str(obj)
    exe = work / ('OblivionDetection' if detection else 'OblivionProbe')
    if scoped:
        exe = work / 'OblivionScoped'
    if lookup:
        exe = work / 'OblivionLookup'
    if stop:
        exe = work / ('OblivionStop' if game else 'OblivionStopProbe')
    if trial:
        exe = work / 'OblivionEventTrial'
    if scene:
        exe = work / 'OblivionScene'
    if cache:
        exe = work / ('OblivionCache' if game else 'OblivionCacheProbe')
    if allies:
        exe = work / ('OblivionAllies' if game else 'OblivionAlliesProbe')
    if overlap:
        exe = work / 'OblivionAlliesOverlap'
    if animation:
        suffix = {'check': 'Check', 'alternate': 'AB', 'reverse': 'BA'}[animation]
        exe = work / f'OblivionAnimation{suffix}'
    if breakdown:
        exe = work / 'OblivionBreakdown'
    subprocess.run(link_args(commands[-1], replacements, str(exe)), cwd=root, check=True)
    print(exe)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument('--detection', action='store_true', help='measure original detection-list lookups')
    modes.add_argument('--cache', action='store_true', help='enable INI-controlled cache in the timing build')
    modes.add_argument('--game-cache', action='store_true', help='cache support without timing or script edits')
    modes.add_argument('--breakdown', action='store_true', help='time actor work and count lock callers')
    modes.add_argument('--scoped', action='store_true', help='split time inside and outside RunDetection')
    modes.add_argument('--lookup', action='store_true', help='fused active event and target query')
    modes.add_argument('--stop', action='store_true', help='compare or time combat exit processing')
    modes.add_argument('--game-stop', action='store_true', help='combat exit route without probe hooks')
    modes.add_argument('--event-trial', action='store_true', help='compare predicted joins with the original')
    modes.add_argument('--scene', action='store_true', help='trace skeleton dependencies and combat event creation')
    modes.add_argument(
        '--animation', choices=('check', 'alternate', 'reverse'), help='compare shared and thread-local time'
    )
    modes.add_argument('--allies', action='store_true', help='periodic allies comparison and timing')
    modes.add_argument('--game-allies', action='store_true', help='periodic allies without timing or script edits')
    modes.add_argument('--allies-overlap', action='store_true', help='test-only repeated event list')
    args = parser.parse_args()
    build(
        detection=args.detection,
        cache=args.cache or args.game_cache,
        game=args.game_cache or args.game_allies or args.game_stop,
        stop=args.stop or args.game_stop,
        allies=args.allies or args.game_allies or args.allies_overlap,
        overlap=args.allies_overlap,
        breakdown=args.breakdown,
        scoped=args.scoped,
        trial=args.event_trial,
        lookup=args.lookup,
        scene=args.scene,
        animation=args.animation,
    )
