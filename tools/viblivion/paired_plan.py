"""One source of scene commands and quality settings for both Linux engines."""

from copy import deepcopy

import bench_plan as plan

# Time from world entry for native, relative to the ready mark for OBVR.
# Commands settle before scoring. Each bracket has room for mark captures.
LOCATIONS = {'market': (32309, 69784, 3512), 'road': (-108139, -8618, 7110)}
WINDOWS = {'market': (22, 34), 'road': (56, 68)}
ENDS = {'market': 36, 'road': 70}
QUIT = 73


def camera(name):
    x, y, z = LOCATIONS[name]
    return ['CloseAllMenus', 'set gamehour to 12', 'set timescale to 0', 'fw 00038EEE',
            f'player.setpos x {x}', f'player.setpos y {y}', f'player.setpos z {z}',
            'player.setangle x 0', 'player.setangle z 0']


def events(native):
    # The native harness closes stray script menus itself.
    entry = ['KeepRunning 1'] if native else ['tgm']
    entry += ['setgs fVanityModeAutoDelay 100000']
    mark = ['Heading 0'] if native else []
    return [(2, 'start', entry), (5, 'city', ['coc ICMarketDistrict01']),
            (14, 'cityready', camera('market')), (18, 'market', mark), (36, 'marketend', mark),
            (38, 'country', ['cow Tamriel -27 -3']), (48, 'roadready', camera('road')),
            (52, 'road', mark), (70, 'roadend', mark)]


def quality():
    edits = deepcopy(plan.settings(False, False))
    for section in ('General', 'VR'):
        del edits[section]
    # A physical stick can move the observer between the scripted marks.
    edits['Controls'] = {'bUse Joystick': 0}
    edits['General'] = dict(SIntroSequence='', SMainMenuMovieIntro='', bDisplayMissingContentDialogue=0)
    edits['Display'].update(bDoActorShadows=1, bActorSelfShadowing=1, bEquippedTorchesCastShadows=1,
                            bDoCanopyShadowPass=1, iShadowFilter=2, fSpecularLOD1=1000, fSpecularLOD2=1300,
                            fDefaultFOV=75, bFSR=0)
    edits['LOD']['fLODMultTrees'] = 2
    edits['Water']['bUseWaterReflections'] = 1
    return edits


EARLY = ('early', 'early-grass', 'early-leaves', 'early-proof')
FOG = ('fog', 'fog-grass', 'fog-leaves', 'fog-proof')
QUAD = ('quad', 'quad-grass', 'quad-proof')
ALPHA = ('alpha', 'alpha-proof')
GEOMETRY = ('land', 'grass', 'both', 'proof')


def preset(template, native, vr, profile=False, release=False, geometry=None, alpha=None, early=None, fog=None, quad=None):
    if quad is not None and (quad not in QUAD or not native or geometry or alpha or release or early or fog):
        raise ValueError('quad requires a standalone native run')
    if quad == 'quad-proof' and profile:
        raise ValueError('quad readbacks invalidate GPU timings')
    if fog is not None and (fog not in FOG or not native or geometry or alpha or release or early):
        raise ValueError('fog requires a standalone native run')
    if fog == 'fog-proof' and profile:
        raise ValueError('fog readbacks invalidate GPU timings')
    if early is not None and (early not in EARLY or not native or geometry or alpha or release):
        raise ValueError('vegetation requires a standalone native run')
    if early == 'early-proof' and profile:
        raise ValueError('vegetation readbacks invalidate GPU timings')
    if alpha is not None and (alpha not in ALPHA or not native or geometry or release):
        raise ValueError('alpha requires a standalone native run')
    if alpha == 'alpha-proof' and profile:
        raise ValueError('alpha readbacks invalidate GPU timings')
    if geometry is not None and (geometry not in GEOMETRY or not native or release):
        raise ValueError('geometry requires a standalone native run')
    if geometry == 'proof' and profile:
        raise ValueError('readbacks invalidate GPU timings')
    if release and not (native and vr):
        raise ValueError('stereo release requires native XR')
    edits = quality()
    if native:
        settings = plan.settings(vr, profile)
        edits['VR'] = settings['VR']
        if quad:
            edits['Display'].update(bBenchQuadGrass=1, bBenchEarlyLeaves=int(quad != 'quad-grass'),
                                    bBenchEarlyProof=int(quad == 'quad-proof'))
        if fog:
            edits['Display'].update(bBenchFogGrass=int(fog != 'fog-leaves'),
                                    bBenchFogLeaves=int(fog != 'fog-grass'),
                                    bBenchFogProof=int(fog == 'fog-proof'))
        if early:
            edits['Display'].update(bBenchEarlyGrass=int(early != 'early-leaves'),
                                    bBenchEarlyLeaves=int(early != 'early-grass'),
                                    bBenchEarlyProof=int(early == 'early-proof'))
        if alpha:
            edits['Display'].update(bBenchAlpha=1, bBenchAlphaProof=int(alpha == 'alpha-proof'))
        if geometry:
            edits['Display'].update(bBenchLand=int(geometry != 'grass'), bBenchGrass=int(geometry != 'land'),
                                    bBenchGeometryProof=int(geometry == 'proof'))
        if release:
            edits['VR']['bBenchStereoRelease'] = 1
        edits['General'].update(settings['General'])
        edits['Display']['bVkProfile'] = int(profile)
        edits['General']['fHarnessQuitAfter'] = QUIT
        edits['General']['sHarnessConsole'] = ';'.join(
            f'{t}:{cmd}' for t, _, cmds in events(True) for cmd in cmds)
    elif vr:
        edits['Display'].update({'iSize W': plan.EYE[0], 'iSize H': plan.EYE[1]})
    return plan.apply_settings(template, edits)


def hand_script(vr, single=False):
    if single and not vr:
        raise ValueError('single pass requires XR')
    w, h = plan.EYE if vr else plan.DESKTOP
    lines = [f'ini Render Enabled={int(vr)}', 'ini Render GrassAllAround=0',
             'ini Render Stereo='+('dual' if vr else 'none'), f'ini Render SinglePassStereo={int(single)}',
             f'ini Render GameResolutionWidth={w}', f'ini Render GameResolutionHeight={h}',
             'ini SelfCheck ShowPanel=0', 'ini Hands Enabled=0', 'ini Debug FrameClockTrace=1']
    if vr:
        lines += ['ini Render LatePoseWait=1', 'ini Performance Enabled=1', 'ini Performance Ring=0',
                  'ini Performance GpuTiming=0', 'ini Performance Sampler=0',
                  'ini Performance StartAfterSeconds=30', 'ini Performance CaptureSeconds=68',
                  'ini Performance MaxRecords=262144', 'expect Performance: export']
    lines += ['expect HandScript: finished', 'reject HandScript: WARNING', 'reject Dialogue focus']
    timeline = events(False)
    lines += [f'console-at {tag} {cmd}' for _, tag, cmds in timeline for cmd in cmds]
    previous = -12
    for at, tag, _ in timeline:
        lines += [f'wait {at-previous}', 'mark '+tag]
        previous = at
    return '\n'.join(lines+['wait 19' if vr else 'wait 4'])+'\n'
