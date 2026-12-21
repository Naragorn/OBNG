"""Exercise the two consumers of one event byte in the pinned lab image."""

from hit import RECORD, put, resume
from unicorn import x86_const as x


def branches(lab, flag, *, observe_reaction=False):
    dealt = 0x14485DB0D
    taken = 0x14485E5B8
    cpu = lab.machine([dealt, taken, 0x14472D6D2])
    cpu.reg_write(x.UC_X86_REG_R15, RECORD)
    event = cpu.reg_read(x.UC_X86_REG_RSP) + 0x20
    put(cpu, RECORD + 0x12, "B", flag)
    resume(cpu, 0x14472D6D2, {0x14472D6DB}, {})
    cpu.reg_write(x.UC_X86_REG_RDI, event)
    cpu.reg_write(x.UC_X86_REG_RSI, event)
    cpu.reg_write(x.UC_X86_REG_R14, 0)
    # The observer takes only the first fall-through. No data bytes change.
    start = 0x14485DB17 if observe_reaction else dealt
    first = resume(cpu, start, {0x14485DB17, 0x14485E381}, {})
    second = resume(cpu, taken, {0x14485E5C2, 0x14485E699}, {})
    return first == 0x14485DB17, second == 0x14485E699


def split(lab, path):
    """Run the listener walk or pawn event on its own. Stub both outputs."""
    from hit import ARRAY, FIRST, SECOND, TARGET, get

    invoke, pawn = 0x142931EF0, 0x1446B70F0
    table = 0x14734C0A0
    entry, gate, loop, notify = 0x144865960, 0x144865997, 0x144865A19, 0x144865A7F
    call, end = 0x144865AAB, 0x144865AB0
    cpu = lab.machine([entry, table, invoke, pawn])
    cpu.reg_write(x.UC_X86_REG_RCX, TARGET)
    cpu.reg_write(x.UC_X86_REG_R8, RECORD)
    cpu.reg_write(x.UC_X86_REG_R9, RECORD + 0x100)
    put(cpu, TARGET + 0xAA8, "QI", ARRAY, 2)
    put(cpu, ARRAY, "QQQQ", FIRST, 3, SECOND, 3)
    for p in (FIRST, SECOND):
        put(cpu, p, "Q", table)
    events = []

    def listener(m):
        assert m.reg_read(x.UC_X86_REG_RDX) == RECORD
        events.append("listener")
        return 1

    def actor(m):
        assert m.reg_read(x.UC_X86_REG_RCX) == TARGET
        assert m.reg_read(x.UC_X86_REG_R8) == RECORD
        events.append("pawn")
        return 0

    resume(cpu, entry, {gate}, {})
    if path == "delegates":
        resume(cpu, loop, {call}, {invoke: listener})
        assert get(cpu, TARGET + 0xABC, "I") == 0
    elif path == "pawn":
        resume(cpu, notify, {end}, {pawn: actor})
    else:
        raise ValueError("unknown probe")
    return events
