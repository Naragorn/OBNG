"""Fixed native Linux workload. Times in seconds since the first world entry."""

import hashlib
from pathlib import Path

import combat

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parents[1]
SAVE = 'OBVRHarnessTall'
SAVE_SHA = '0fec42bd053fec13c49a42e59d00072b7aad65ea12a7504743229966b6f32fac'
INI_SHA = 'df5a213ff8c54f50b13a9cfe932492d3aeed086b09a4e6fde22ad7eec7051ac2'
PLUGINS = HERE / 'official-plugins.txt'
QUIT = 68
STRESS_QUIT = 95
WINDOWS = {'market': (20, 32), 'road': (52, 64)}
STRESS_WINDOWS = {**WINDOWS, 'wave': (78, 90)}
DESKTOP = (1280, 800)
EYE = (4036, 3376)
RATE = 90
POWER = 15_000_000


def digest(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def events(stress=False):
    # The archived stress variant is for diagnosing December's captures.
    # Do not schedule it on the Deck after the recorded Vulkan device loss.
    setup, world, wave, *_ = combat.fifty(False)
    daytime = world[2][:3] + ['player.setangle x 0']
    return [
        (2, ['KeepRunning 1', setup[2][0]]),
        (5, ['coc ICMarketDistrict01']),
        (15, daytime),
        (18, ['Heading 0']),
        (34, ['Heading 0']),
        (36, [setup[2][1]]),
        (48, daytime + (world[2][5:] if stress else [])),
        (50, ['Heading 0']),
        (66, ['Heading 0']),
    ] + ([(68, wave[2])] if stress else [])


def commands(stress=False):
    return [(t, cmd) for t, group in events(stress) for cmd in group]


def settings(vr, profile, stress=False):
    width, height = DESKTOP
    return {
        'General': dict(SIntroSequence='', SMainMenuMovieIntro='', sHarnessLoadSave=SAVE,
                        fHarnessQuitAfter=STRESS_QUIT if stress else QUIT, bHarnessAlwaysActive=1, bHarnessGodMode=1,
                        bDisplayMissingContentDialogue=0, bFPSLog=0, bFPSLogFrames=0,
                        bProfilePhases=int(profile), bHarnessConsoleLog=1,
                        sHarnessConsole=';'.join(f'{t}:{cmd}' for t, cmd in commands(stress))),
        'Display': {'bFull Screen': 0, 'iSize W': width, 'iSize H': height,
                    'bNativeResolution': 0, 'iSceneScale': 100, 'iPresentInterval': 0, 'iMaxFPS': 0,
                    'bDoSpecularPass': 1, 'iMultiSample': 0, 'iTexMipMapSkip': 0,
                    'bDrawShadows': 1, 'bShadowsOnGrass': 1, 'iShadowMapResolution': 1024,
                    'iActorShadowCountExt': 10, 'iActorShadowCountInt': 10, 'bVkProfile': int(profile)},
        'VR': dict(bEnabled=int(vr), iHeadset=int(vr), bShareOnce=1),
        'Audio': dict(bSoundEnabled=0),
        'BlurShaderHDR': dict(bDoHighDynamicRange=1),
        'Grass': dict(iMinGrassSize=80, fGrassStartFadeDistance=7000, fGrassEndDistance=8000),
        'LOD': dict(fLODFadeOutMultActors=15, fLODFadeOutMultItems=15, fLODFadeOutMultObjects=15),
        'Water': dict(bUseWaterHiRes=1, bUseWaterReflectionsActors=1, bUseWaterReflectionsTrees=1,
                      bUseWaterReflectionsMisc=1, bUseWaterReflectionsStatics=1),
    }


def preset(source, vr, profile, stress=False):
    # Avoid a player INI and ambiguous duplicate keys. Preserve unrelated
    # bytes in the retail template, including comments and legacy text.
    return apply_settings(source, settings(vr, profile, stress))


def apply_settings(source, edits):
    sections = {s.lower(): s for s in edits}
    result = []
    section = None
    seen = set()
    for line in source.decode('latin1').splitlines():
        stripped = line.strip()
        if stripped.startswith('[') and stripped.endswith(']'):
            section = sections.get(stripped[1:-1].lower())
            if section:
                if section in seen:
                    raise ValueError(f'duplicate INI section {section}')
                seen.add(section)
                result.append(line)
                result.extend(f'{k}={v}' for k, v in edits[section].items())
                continue
        if section and '=' in line and line.split('=', 1)[0].strip().lower() in map(str.lower, edits[section]):
            continue
        result.append(line)
    for section, values in edits.items():
        if section not in seen:
            result.append(f'[{section}]')
            result.extend(f'{k}={v}' for k, v in values.items())
    return ('\r\n'.join(result)+'\r\n').encode('latin1')
