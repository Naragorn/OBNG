"""Exercise the initial Altar checks offline. Stop before any cast or diagnostic."""

import hashlib
import struct

from unicorn import (
    UC_ARCH_X86,
    UC_HOOK_CODE,
    UC_MODE_64,
    UC_PROT_EXEC,
    UC_PROT_READ,
    UC_PROT_WRITE,
    Uc,
)
from unicorn.x86_const import (
    UC_X86_REG_R8,
    UC_X86_REG_R9,
    UC_X86_REG_RCX,
    UC_X86_REG_RDX,
    UC_X86_REG_RIP,
    UC_X86_REG_RSP,
)

from tools.re.moo.catalog import Image

SHA256 = "b7be7e6ebe9424f6fdf274f5e7a59372de103e043ab5b66c60e021c0c89df457"
ENTRY = {
    "teleport": 0x146554E60,
    "transform": 0x146554BA0,
    "hit": 0x146557770,
    "freeze": 0x146571D70,
    "unfreeze": 0x146571DE0,
}
DIAGNOSTICS = {0x146554F4F, 0x146554E0B, 0x146557816, 0x146571DB7, 0x146571E27}
RETURNS = {0x146571DD7, 0x146571E47}
REASONS = {
    0x148610F10: "unpaired",
    0x148610F38: "missing",
    0x148611C98: "missing",
    0x148611040: "unexpected",
    0x148615360: "already frozen",
    0x1486153F0: "not frozen",
}
CASTS = {
    0x146554C52: (0x148FE4BA0, "MobileObject"),
    0x1465577E4: (0x148FE4B18, "Actor"),
}
PENDING_EXIT = 0x146554E21
PAIR, ORIGINAL, HOST, STACK = 0x200000, 0x200100, 0x200300, 0x201000
CONTROLLER, GLOBAL = 0x200600, 0x14941F808
PAGE = 0x1000


def load_pages(path):
    image = Image(path)
    if hashlib.sha256(image.data).hexdigest() != SHA256:
        raise ValueError("unexpected Remastered build")
    helpers = [
        0x140D4A910,
        0x1416D6750,
        0x140D890E0,
        0x140EA20E0,
        0x1465DA4D0,
        0x1465D5480,
    ]
    pages = {
        va & -PAGE: UC_PROT_READ | UC_PROT_EXEC for va in [*ENTRY.values(), *helpers]
    }
    pages[0x148FD5000] = UC_PROT_READ
    result = []
    for va, mode in pages.items():
        start = image.offset(va)
        end = image.offset(va + PAGE - 1) + 1
        if end - start != PAGE:
            raise ValueError("incomplete page")
        result.append((va, mode, image.data[start:end]))
    return result


def stop(cpu, address, size, data):
    if (
        address in DIAGNOSTICS
        or address in CASTS
        or address in RETURNS
        or address == PENDING_EXIT
    ):
        cpu.emu_stop()


def outcome(cpu):
    pc = cpu.reg_read(UC_X86_REG_RIP)
    if pc in DIAGNOSTICS:
        return REASONS[cpu.reg_read(UC_X86_REG_RDX)]
    if pc in RETURNS:
        return "returned"
    if pc == PENDING_EXIT:
        return "pending"
    if pc not in CASTS:
        raise RuntimeError(f"unexpected stop at {pc:#x}")
    target, name = CASTS[pc]
    if (
        cpu.reg_read(UC_X86_REG_RCX),
        cpu.reg_read(UC_X86_REG_R8),
        cpu.reg_read(UC_X86_REG_R9),
    ) != (ORIGINAL, 0x148FE4AF0, target):
        raise RuntimeError("unexpected cast arguments")
    return name


class Probe:
    def __init__(self, pages, missing=None):
        self.pages = pages
        self.pointer = 0 if missing == "pair" else PAIR
        self.entry = struct.pack(
            "<QQB",
            0 if missing == "original" else ORIGINAL,
            0 if missing == "host" else HOST,
            missing != "active",
        )
        self.flag = b"\x00"
        self.set_pause_state(1, ())

    def set_pause_state(self, mode, reasons):
        self.controller = bytearray(0x1E0)
        self.controller[0x10] = mode
        struct.pack_into(
            "<10I", self.controller, 0x178, *reasons, *([0] * (10 - len(reasons)))
        )

    def pause_state(self):
        slots = struct.unpack_from("<10I", self.controller, 0x178)
        return self.controller[0x10], tuple(x for x in slots if x)

    def begin_teleport(self):
        self.flag = b"\x01"

    def pending(self):
        return self.flag == b"\x01"

    def run(self, callback):
        # A fresh CPU keeps all other arguments identical on repeated deliveries.
        cpu = Uc(UC_ARCH_X86, UC_MODE_64)
        for address, mode, data in self.pages:
            cpu.mem_map(address, PAGE, mode)
            cpu.mem_write(address, data)
        cpu.mem_map(PAIR, 2 * PAGE, UC_PROT_READ | UC_PROT_WRITE)
        cpu.mem_map(GLOBAL & -PAGE, PAGE, UC_PROT_READ)
        cpu.mem_write(GLOBAL, struct.pack("<Q", CONTROLLER))
        cpu.mem_write(CONTROLLER, bytes(self.controller))
        cpu.mem_write(PAIR, self.entry)
        cpu.mem_write(ORIGINAL + 0xE0, self.flag)
        cpu.reg_write(UC_X86_REG_RSP, STACK + 0x808)
        cpu.reg_write(UC_X86_REG_RCX, self.pointer)
        cpu.hook_add(UC_HOOK_CODE, stop)
        cpu.emu_start(ENTRY[callback], 0, timeout=100000, count=512)
        self.flag = bytes(cpu.mem_read(ORIGINAL + 0xE0, 1))
        self.controller = cpu.mem_read(CONTROLLER, len(self.controller))
        return outcome(cpu)
