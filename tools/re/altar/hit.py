"""Two bounded, independent experiments on the pinned private image."""

import hashlib
import struct

from callbacks import PAGE, SHA256
from unicorn import (
    UC_ARCH_X86,
    UC_HOOK_CODE,
    UC_MODE_64,
    UC_PROT_EXEC,
    UC_PROT_READ,
    Uc,
)
from unicorn import x86_const as x

from tools.re.moo.catalog import Image

SOURCE, TARGET, PROCESS = 0x210000, 0x211000, 0x212000
FIRST, SECOND, RECORD = 0x213000, 0x213100, 0x213200
ARRAY, NODE, STACK = 0x214000, 0x214100, 0x217000
PLAYER, CHARACTER = 0x14861CBA0, 0x148649520
PROCESSES = {"high": 0x1486261C0, "middle": 0x148624F78, "low": 0x14864A570}
MELEE, BASH = 0x146557770, 0x146557B30


def put(cpu, address, fmt, *values):
    cpu.mem_write(address, struct.pack("<" + fmt, *values))


def get(cpu, address, fmt="Q"):
    return struct.unpack("<" + fmt, cpu.mem_read(address, struct.calcsize("<" + fmt)))[
        0
    ]


def resume(cpu, start, stops, stubs):
    """Model only explicit external boundaries. Fail if execution goes elsewhere."""

    def observe(machine, pc, _size, _data):
        if pc in stops:
            machine.emu_stop()
        elif pc in stubs:
            result = stubs[pc]
            if result is not None:
                machine.reg_write(x.UC_X86_REG_RAX, result(machine))
            sp = machine.reg_read(x.UC_X86_REG_RSP)
            machine.reg_write(x.UC_X86_REG_RSP, sp + 8)
            machine.reg_write(x.UC_X86_REG_RIP, get(machine, sp))

    hook = cpu.hook_add(UC_HOOK_CODE, observe)
    try:
        cpu.emu_start(start, 0, timeout=500000, count=1024)
    finally:
        cpu.hook_del(hook)
    pc = cpu.reg_read(x.UC_X86_REG_RIP)
    if pc not in stops:
        raise RuntimeError(f"unexpected stop at {pc:#x}")
    return pc


def cast(cpu):
    args = tuple(
        cpu.reg_read(reg)
        for reg in (
            x.UC_X86_REG_RCX,
            x.UC_X86_REG_RDX,
            x.UC_X86_REG_R8,
            x.UC_X86_REG_R9,
        )
    )
    if args[0] not in (SOURCE, TARGET) or args[1:] != (0, 0x148FE4AF0, 0x148FE4B18):
        raise RuntimeError("unexpected Actor cast")
    return args[0]


class Lab:
    def __init__(self, path):
        self.image = Image(path)
        if hashlib.sha256(self.image.data).hexdigest() != SHA256:
            raise ValueError("unexpected Remastered build")

    def read(self, address, fmt="Q"):
        return struct.unpack_from(
            "<" + fmt, self.image.data, self.image.offset(address)
        )[0]

    def check_routes(self):
        for table in (PLAYER, CHARACTER):
            for slot, function in (
                (0x868, 0x1465A5160),
                (0x860, 0x1465A5220),
                (0x4B0, 0x1465A84F0),
            ):
                if self.read(table + slot) != function:
                    raise ValueError(f"unexpected function in slot {slot:#x}")
        for site, target in (
            (0x144865D4B, MELEE),
            (0x144982BCD, MELEE),
            (0x14486626F, BASH),
            (0x1465A51DF, 0x14472D390),
        ):
            if site + 7 + self.read(site + 3, "i") != target:
                raise ValueError(f"unexpected callback at {site:#x}")

    def machine(self, addresses):
        cpu = Uc(UC_ARCH_X86, UC_MODE_64)
        for page in {va & -PAGE for va in addresses}:
            off = self.image.offset(page)
            cpu.mem_map(page, PAGE, UC_PROT_READ | UC_PROT_EXEC)
            cpu.mem_write(page, self.image.data[off : off + PAGE])
        cpu.mem_map(SOURCE, 8 * PAGE)
        cpu.reg_write(x.UC_X86_REG_RSP, STACK + 8)
        put(cpu, SOURCE, "Q8xI", PLAYER, 0x14)
        put(cpu, TARGET, "Q8xI", CHARACTER, 0x1FC43)
        return cpu

    def deliver(self, kind, blocked=False, missing=None):
        """Start at a real record consumer. Stop before +0x860 computes a result."""
        table, callback, caller, skip = {
            "melee": (0x147D76958, MELEE, 0x1465578CC, 0x1448527DD),
            "bash": (0x148611D08, BASH, 0x1465C8C36, 0x1447FBA2A),
        }[kind]
        consumer = self.read(table + 8)
        cpu = self.machine(
            [
                consumer,
                0x144597640,
                0x140D4A910,
                0x1416D6750,
                0x140EA20E0,
                callback,
                0x146BFC4D6,
                0x144595FA0,
                0x1465C8C00,
                0x14870FE74,
                PLAYER + 0x868,
                0x1465A5200,
            ]
        )
        put(cpu, FIRST, "QQBxB", 0 if missing == "source" else SOURCE, 0, 1, blocked)
        put(cpu, SECOND, "QQB", 0 if missing == "target" else TARGET, 0, 1)
        put(cpu, RECORD, "Q8xQQ", table, FIRST, callback)
        if kind == "melee":
            put(cpu, RECORD + 0x20, "fIQB", 0.625, 3, SECOND, 1)
        else:
            put(cpu, RECORD + 0x20, "Q", SECOND)
        cpu.reg_write(x.UC_X86_REG_RCX, RECORD)
        stubs = {0x146BFC4D6: cast, 0x144595FA0: None}
        pc = resume(cpu, consumer, {caller, skip}, stubs)
        if pc == skip:
            return None
        resume(cpu, pc, {0x1465A51AE}, stubs)
        sp = cpu.reg_read(x.UC_X86_REG_RSP)
        source = cpu.reg_read(x.UC_X86_REG_RCX)
        target = get(cpu, sp + 0x20)
        return (
            callback,
            caller,
            get(cpu, source + 16, "I"),
            get(cpu, target + 16, "I") if target else None,
            cpu.reg_read(x.UC_X86_REG_R8),
            get(cpu, sp + 0x28, "I"),
            get(cpu, sp + 0x30, "f"),
            get(cpu, sp + 0x38, "B"),
        )

    def apply(self, process, existing, damage):
        """Enter after difficulty adjustment. Simulate allocation and base form access."""
        table = PROCESSES[process]
        cpu = self.machine(
            [
                CHARACTER + 0x5B8,
                table + 0x538,
                0x1465A86A2,
                0x1465ADE90,
                0x146684E40,
                0x146890990,
                0x146811260,
                0x146883E20,
                0x146884420,
                0x14870EB30,
                0x144702CB0,
                self.read(CHARACTER + 0x310),
            ]
        )
        put(cpu, TARGET + 0x138, "Q", PROCESS)
        put(cpu, PROCESS, "Q", table)
        if existing is not None:
            put(cpu, PROCESS + 0xF0, "Q", ARRAY)
            put(cpu, ARRAY, "Q", NODE)
            put(cpu, NODE, "B3xf", 8, existing)
        cpu.reg_write(x.UC_X86_REG_RSP, STACK)
        cpu.reg_write(x.UC_X86_REG_RBX, TARGET)
        cpu.reg_write(x.UC_X86_REG_RDI, SOURCE)
        cpu.reg_write(
            x.UC_X86_REG_XMM6, int.from_bytes(struct.pack("<f", damage), "little")
        )
        cpu.reg_write(x.UC_X86_REG_XMM8, self.read(0x14870EB30, "I"))
        stubs = {
            self.read(CHARACTER + 0x310): lambda _: 0,
            0x144702CB0: lambda m: {8: NODE, 0x90: ARRAY}[m.reg_read(x.UC_X86_REG_RCX)],
        }
        end = {0x1465ADF32, 0x1465A86C7}
        store = resume(cpu, 0x1465A86A2, end | {0x146883E6B, 0x146883EA3}, stubs)
        if store in end:
            store = None
        else:
            resume(cpu, store, end, stubs)
        cpu.reg_write(x.UC_X86_REG_RCX, PROCESS + 0xD0)
        cpu.reg_write(x.UC_X86_REG_RDX, 8)
        put(cpu, STACK, "Q", STACK + 16)
        cpu.reg_write(x.UC_X86_REG_RSP, STACK)
        resume(cpu, 0x146884400, {STACK + 16}, {})
        bits = cpu.reg_read(x.UC_X86_REG_XMM0) & 0xFFFFFFFF
        return store, struct.unpack("<f", bits.to_bytes(4, "little"))[0]

    def skip_one_melee(self):
        """Leave the source flags alone and emulate one jump to the normal cleanup."""
        site, cleanup, release = 0x1448527DA, 0x1448527DD, 0x14458C0A0
        consumer = self.read(0x147D76958 + 8)
        cpu = self.machine(
            [consumer, 0x144597640, 0x140D4A910, 0x1416D6750, 0x140EA20E0, release]
        )
        put(cpu, FIRST, "QQB", SOURCE, 0, 1)
        put(cpu, SECOND, "QQB", TARGET, 0, 1)
        put(cpu, RECORD, "Q8xQQ8xQ", 0x147D76958, FIRST, MELEE, SECOND)
        put(cpu, STACK + 8, "Q", STACK + 0x40)
        cpu.reg_write(x.UC_X86_REG_RCX, RECORD)
        resume(cpu, consumer, {site}, {})
        if (
            cpu.reg_read(x.UC_X86_REG_RCX) != FIRST
            or cpu.reg_read(x.UC_X86_REG_R8) != SECOND
            or bytes(cpu.mem_read(site, 3)) != b"\xff\x57\x18"
        ):
            raise ValueError("unexpected consumer")
        released = []

        def observe_release(machine):
            released.append(machine.reg_read(x.UC_X86_REG_RCX))
            return 0

        resume(cpu, cleanup, {STACK + 0x40}, {release: observe_release})
        return released
