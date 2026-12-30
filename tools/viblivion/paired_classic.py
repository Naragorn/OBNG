#!/usr/bin/env python3
"""Use the real OBVR slot manager with the same staged input files as native."""

import importlib.util
import shutil
import sys

import bench_plan as plan
from bench_frames import require
from bench_native import ROOT
from paired_plan import preset

OBVR = plan.PROJECT.parent/'OBVR'
TOOLS = OBVR/'tools'
HELPER = OBVR/'artifacts/deck-test/game'
INPUT = ROOT/'input'


def isolate(game_data):
    # The slot mirror links all game assets. Retain its OBVR-only support
    # meshes and menus. Never follow a writable path into the player tree.
    require(not game_data.is_symlink(), 'unexpected slot Data link')
    for src in (INPUT/'Data').iterdir():
        target = game_data/src.name
        require(target.is_symlink() or not target.exists(), f'not a private mirror link: {target}')
        target.unlink(missing_ok=True)
        target.symlink_to(src)
    actual = {p.name for p in game_data.iterdir() if p.suffix.lower() in ('.esm', '.esp', '.bsa')}
    expected = {p.name for p in (INPUT/'Data').iterdir() if p.is_file()}
    require(actual == expected, 'unexpected mod or archive')


def runner_module():
    sys.path.insert(0, str(TOOLS))
    spec = importlib.util.spec_from_file_location('runner', TOOLS/'hand-script-run.py')
    runner = importlib.util.module_from_spec(spec)
    sys.modules['runner'] = runner
    spec.loader.exec_module(runner)
    runner.GAME_DIR = HELPER
    runner.PROTON = runner.STEAM/'steamapps/common/Proton 11.0/proton'
    original = runner.logic.headless_command

    def uncapped(command, width, height):
        args = original(command, width, height)
        index = args.index('-r')+1
        args[index] = '1000'
        return args

    runner.logic.headless_command = uncapped
    return runner


def main():
    runner = runner_module()
    args = runner.parse_args()
    require(args.parallel and args.exclusive and args.headless and args.no_steamvr and not args.light,
            'only exclusive full-size stand-in slot runs')
    require(args.save == plan.SAVE and not args.game_ini and not args.plugin_off and not args.data_from,
            'fixed save, INI and assets')

    class Pair(runner.Run):
        def shot(self, name):
            # Screenshot conversion on the Deck can overlap both timing windows.
            pass

        def build_mirror(self):
            super().build_mirror()
            isolate(self.game_dir/'Data')

        def prepare_prefix(self):
            super().prepare_prefix()
            local = self.compat/runner.USER_DIR/'AppData/Local/Oblivion/Plugins.txt'
            save = self.saves_dir/(plan.SAVE+'.ess')
            for path in (self.game_ini, local, save):
                require(path.resolve().is_relative_to(self.compat.resolve()), 'prefix escape')
                path.parent.mkdir(parents=True, exist_ok=True)
                path.unlink(missing_ok=True)
            sidecar = save.with_suffix('.obse')
            sidecar.unlink(missing_ok=True)
            shutil.copyfile(INPUT/save.name, save)
            shutil.copyfile(INPUT/plan.PLUGINS.name, local)
            vr = 'ini Render Enabled=1' in self.script.read_text().splitlines()
            self.game_ini.write_bytes(preset((INPUT/'Oblivion_default.ini').read_bytes(), False, vr))
            folder = self.run_dir.parent.parent
            shutil.copyfile(local, folder/'loadorder.txt')
            shutil.copyfile(self.game_ini, folder/'start.ini')
            require(plan.digest(save) == plan.SAVE_SHA, 'unexpected save')

    return Pair(args).main()


if __name__ == '__main__':
    sys.exit(main())
