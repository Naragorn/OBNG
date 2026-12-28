"""Private cache lock and optional temporary loose files for blocking Proton launches."""
from contextlib import contextmanager, ExitStack
from pathlib import Path
import os
import subprocess
import sys

from records import require


@contextmanager
def locked(root):
    root.mkdir(exist_ok=True, parents=True)
    with (root/'.landscape.lock').open('a+b') as handle:
        if os.name == 'nt':
            import msvcrt
            msvcrt.locking(handle.fileno(), msvcrt.LK_NBLCK, 1)
        else:
            import fcntl
            fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield


def child(folder, name):
    hits = [p for p in folder.iterdir() if p.name.lower() == name.lower()]
    require(len(hits) <= 1, f'ambiguous path {folder/name}')
    return hits[0] if hits else folder/name


def unlink(target, source):
    require(target.is_symlink() and target.readlink() == source, f'changed during launch: {target}')
    target.unlink()


def remove_empty(path):
    if path.is_dir() and not path.is_symlink() and not any(path.iterdir()):
        path.rmdir()


def activate(data, cache, command):
    require(sys.platform == 'linux' and command, 'expected a blocking Linux/Proton launch command')
    require(data.is_dir() and not data.is_symlink(), 'expected a private, unlinked Data folder')
    with ExitStack() as cleanup:
        for source in sorted(cache.rglob('*')):
            if not source.is_file():
                continue
            folder = data
            for name in source.relative_to(cache).parts[:-1]:
                folder = child(folder, name)
                require(not folder.is_symlink(), f'refusing linked folder {folder}')
                if not folder.exists():
                    folder.mkdir()
                    cleanup.callback(remove_empty, folder)
                require(folder.is_dir(), f'expected directory {folder}')
            target = child(folder, source.name)
            require(not target.exists() and not target.is_symlink(), f'existing loose LOD {target}')
            target.symlink_to(source)
            cleanup.callback(unlink, target, source)
        return subprocess.run(command).returncode
