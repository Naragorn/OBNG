#!/usr/bin/env python3
"""How a game process ended, seen from outside and without tracing it: its exit status from a pidfd.

  tools/exit-status.py --ancestor <pid> [--name Main] [--seconds 600]

Waits for a process with that thread name (Wine names Oblivion.exe's main thread "Main") below <pid> in the process
tree, opens a pidfd on it, waits for its end and prints what the kernel kept: an exit code, or the signal that killed
it, and whether a core was dumped (PIDFD_GET_INFO with PIDFD_INFO_EXIT, Linux 6.15 or newer; the pidfd has to be
open before the parent reaps the process). Reads only; the process is not stopped or slowed.
"""
import argparse
import ctypes
import fcntl
import os
import select
import signal
import struct
import time

PIDFD_INFO_EXIT = 1 << 3
PIDFD_INFO_COREDUMP = 1 << 4
SIZE = 128


def get_info(fd):
    command = (3 << 30) | (SIZE << 16) | (0xFF << 8) | 11  # _IOWR(PIDFS_IOCTL_MAGIC, 11, struct pidfd_info)
    data = bytearray(SIZE)
    struct.pack_into("Q", data, 0, PIDFD_INFO_EXIT | PIDFD_INFO_COREDUMP)
    fcntl.ioctl(fd, command, data)
    return data


def ancestors(pid):
    chain = []
    while pid > 1:
        try:
            with open(f"/proc/{pid}/stat") as stat:
                pid = int(stat.read().rsplit(")", 1)[1].split()[1])
        except OSError:
            break
        chain.append(pid)
    return chain


def find(ancestor, name):
    for entry in os.listdir("/proc"):
        if not entry.isdigit():
            continue
        try:
            with open(f"/proc/{entry}/comm") as comm:
                if comm.read().strip() != name:
                    continue
        except OSError:
            continue
        if ancestor in ancestors(int(entry)):
            return int(entry)
    return 0


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--ancestor", type=int, required=True)
    parser.add_argument("--name", default="Main")
    parser.add_argument("--seconds", type=int, default=600)
    args = parser.parse_args()
    deadline = time.time() + args.seconds
    pid = 0
    while pid == 0 and time.time() < deadline and os.path.exists(f"/proc/{args.ancestor}"):
        pid = find(args.ancestor, args.name)
        if pid == 0:
            time.sleep(0.5)
    if pid == 0:
        print("exit-status: no such process appeared")
        return
    libc = ctypes.CDLL(None, use_errno=True)
    fd = libc.syscall(434, pid, 0)  # pidfd_open
    if fd < 0:
        print(f"exit-status: pidfd_open({pid}) failed, errno {ctypes.get_errno()}")
        return
    started = time.strftime("%T")
    select.select([fd], [], [])
    try:
        data = get_info(fd)
    except OSError as error:
        print(f"exit-status: pid {pid} (watched from {started}) ended at {time.strftime('%T')}; no exit information ({error})")
        return
    mask, = struct.unpack_from("Q", data, 0)
    status, = struct.unpack_from("i", data, 60)
    words = struct.unpack_from("4I", data, 64)
    if not mask & PIDFD_INFO_EXIT:
        how = "the kernel gave no exit status"
    elif status & 0x7F:
        number = status & 0x7F
        how = f"killed by signal {number} ({signal.Signals(number).name if number in signal.Signals._value2member_map_ else '?'})" + (
            ", core flag set" if status & 0x80 else "")
    else:
        how = f"exited by itself with code {(status >> 8) & 0xFF}"
    print(f"exit-status: pid {pid} (watched from {started}) ended at {time.strftime('%T')}: {how}; raw status {status:#x}, "
          f"mask {mask:#x}, coredump words {' '.join(f'{w:#x}' for w in words)}")


if __name__ == "__main__":
    main()
