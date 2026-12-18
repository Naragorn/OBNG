#!/usr/bin/env python3
"""In which order the processes below one process end, and how: every descendant's exit status from a pidfd.

  tools/exit-order.py --ancestor <pid> [--seconds 900] [--quiet-names bash,sleep,...]

Scans the process tree below <pid> five times a second, opens a pidfd on every process it sees and prints a line when
one ends: the time, the pid, the parent it had, its name and command line, and an exit code or the signal that killed
it (PIDFD_GET_INFO with PIDFD_INFO_EXIT, Linux 6.15 or newer). Ends when <pid> is gone. Reads only. A process that
lives shorter than a scan is not seen.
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
SIZE = 128
COMMAND = (3 << 30) | (SIZE << 16) | (0xFF << 8) | 11  # _IOWR(PIDFS_IOCTL_MAGIC, 11, struct pidfd_info)
libc = ctypes.CDLL(None, use_errno=True)


def how(fd):
    data = bytearray(SIZE)
    struct.pack_into("Q", data, 0, PIDFD_INFO_EXIT)
    try:
        fcntl.ioctl(fd, COMMAND, data)
    except OSError as error:
        return f"no exit information ({error})"
    mask, = struct.unpack_from("Q", data, 0)
    status, = struct.unpack_from("i", data, 60)
    if not mask & PIDFD_INFO_EXIT:
        return "no exit status kept"
    if status & 0x7F:
        number = status & 0x7F
        name = signal.Signals(number).name if number in signal.Signals._value2member_map_ else "?"
        return f"killed by signal {number} ({name})"
    return f"exit code {(status >> 8) & 0xFF}"


def parents():
    table = {}
    for entry in os.listdir("/proc"):
        if entry.isdigit():
            try:
                with open(f"/proc/{entry}/stat") as stat:
                    table[int(entry)] = int(stat.read().rsplit(")", 1)[1].split()[1])
            except OSError:
                pass
    return table


def below(table, ancestor):
    found = set()
    for pid in table:
        at, steps = pid, 0
        while at in table and at != ancestor and steps < 64:
            at, steps = table[at], steps + 1
        if at == ancestor and pid != ancestor:
            found.add(pid)
    return found


def describe(pid):
    try:
        with open(f"/proc/{pid}/comm") as comm:
            name = comm.read().strip()
        with open(f"/proc/{pid}/cmdline", "rb") as cmdline:
            line = cmdline.read().replace(b"\0", b" ").decode(errors="replace").strip()
    except OSError:
        return "?", ""
    return name, line[-110:]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--ancestor", type=int, required=True)
    parser.add_argument("--seconds", type=int, default=900)
    parser.add_argument("--quiet-names", default="")
    args = parser.parse_args()
    quiet = set(filter(None, args.quiet_names.split(",")))
    watched = {}  # fd -> [pid, parent, name, command line]
    known = set()
    deadline = time.time() + args.seconds
    while time.time() < deadline and (os.path.exists(f"/proc/{args.ancestor}") or watched):
        table = parents()
        for pid in below(table, args.ancestor) - known:
            fd = libc.syscall(434, pid, 0)  # pidfd_open
            if fd >= 0:
                known.add(pid)
                watched[fd] = [pid, table.get(pid, 0), *describe(pid)]
        for entry in watched.values():  # names change after exec and when Wine names a thread
            name, line = describe(entry[0])
            if name != "?":
                entry[2], entry[3] = name, line
        ready, _, _ = select.select(list(watched), [], [], 0.2)
        for fd in ready:
            pid, parent, name, line = watched.pop(fd)
            if name not in quiet:
                stamp = time.strftime("%T") + f".{int(time.time() * 1000) % 1000:03d}"
                print(f"{stamp} {pid} (parent {parent}) {name}: {how(fd)} | {line}", flush=True)
            os.close(fd)


if __name__ == "__main__":
    main()
