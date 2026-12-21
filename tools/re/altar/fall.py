"""Bound the retail timer consumer. Synthetic tuning, no game state or AV writes."""

import struct

from hit import CHARACTER, SECOND, TARGET, put, resume
from unicorn import x86_const as x


def bits(value):
    return struct.unpack("<I", struct.pack("<f", value))[0]


def damage(lab, timer, *, rank=0, blocked=False, attached=False):
    """Stop at the call to +0x4B0, or at either exit. No rider."""
    start = 0x146556149
    call = 0x146556268

    def scalar(value):
        def read(cpu):
            cpu.reg_write(x.UC_X86_REG_XMM0, bits(value))
            return 0

        return read

    def constant(value):
        return lambda _: value

    # Synthetic formula (30 * timer - 10) * (1 - 0.5 * 1).
    stubs = {
        0x144593660: scalar(30),
        0x1445935C0: scalar(-10),
        lab.read(CHARACTER + 0x790): constant(0),
        lab.read(CHARACTER + 0x458): scalar(1),
        0x144593520: scalar(-0.5),
        0x1445934D0: scalar(1),
        0x1465B3590: constant(rank),
        0x144594340: scalar(0.5),
        0x1465AE140: constant(SECOND),
        0x1466B2930: constant(int(blocked)),
        lab.read(CHARACTER + 0x780): constant(SECOND if attached else 0),
        0x1465555C0: constant(0),
        lab.read(CHARACTER + 0x7B8): constant(0),
    }
    cpu = lab.machine([start, CHARACTER + 0x790, *stubs])
    put(cpu, SECOND, "QQB", TARGET, 0, 1)
    cpu.reg_write(x.UC_X86_REG_RSI, SECOND)
    cpu.reg_write(x.UC_X86_REG_RDI, TARGET)
    cpu.reg_write(x.UC_X86_REG_XMM0, bits(1))
    cpu.reg_write(x.UC_X86_REG_XMM7, bits(timer))
    if resume(cpu, start, {call, 0x1465562D1, 0x1465562E3}, stubs) != call:
        return None
    assert cpu.reg_read(x.UC_X86_REG_RCX) == TARGET
    assert cpu.reg_read(x.UC_X86_REG_R9) == 0
    assert cpu.reg_read(x.UC_X86_REG_XMM2) == 0
    word = cpu.reg_read(x.UC_X86_REG_XMM1) & 0xFFFFFFFF
    return struct.unpack("<f", struct.pack("<I", word))[0]
