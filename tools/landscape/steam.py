#!/usr/bin/env python3
"""Proton launch option for Oblivion. Read the [Landscape] section of OBNG.ini."""
from configparser import ConfigParser, Error
import os
from pathlib import Path
import sys

from records import require

ROOT = Path(__file__).resolve().parents[2]


def arguments(env, command):
    require(command and env.get('SteamAppId') == '22330', 'expected Oblivion and %command%')
    data = Path(env.get('STEAM_COMPAT_INSTALL_PATH') or Path.cwd())/'Data'
    require((data/'Oblivion.esm').is_file(), 'missing Oblivion.esm')
    ini = data/'OBSE/Plugins/OBNG.ini'
    config = ConfigParser(interpolation=None, strict=False, inline_comment_prefixes=(';',))
    if ini.exists():
        config.read_string(ini.read_text(encoding='utf-8-sig'))
    if not config.getboolean('Landscape', 'Enabled', fallback=False):
        return command
    require(env.get('STEAM_COMPAT_DATA_PATH'), 'missing Proton prefix')
    prefix = Path(env['STEAM_COMPAT_DATA_PATH'])
    plugins = prefix/'pfx/drive_c/users/steamuser/AppData/Local/Oblivion/Plugins.txt'
    args = [sys.executable, str(ROOT/'tools/landscape/generate.py'),
            '--data', str(data), '--plugins', str(plugins), '--output', str(prefix/'obng-landscape'),
            '--engine', str(ROOT/'build-landscape/obng-landscape')]
    for world in config.get('Landscape', 'Worlds', fallback='60').split(','):
        args.extend(('--world', str(int(world.strip(), 0))))
    if config.getboolean('Landscape', 'DefaultMissing', fallback=False):
        args.append('--default-missing')
    return [*args, '--launch', *command]


if __name__ == '__main__':
    try:
        args = arguments(os.environ, sys.argv[1:])
        os.execvp(args[0], args)
    except (OSError, Error, ValueError) as error:
        sys.exit(f'Landscape: {error}')
