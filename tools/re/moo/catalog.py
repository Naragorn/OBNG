"""Read the pinned classic and Remastered command inventories without loading the games."""

import re
from struct import unpack_from


def registrations(text):
    text = re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.DOTALL)
    pattern = (
        r"(?:g_scriptCommands\.Add\(&k(?:CommandInfo_)?|AddScriptCommand\(k|"
        r'ADD(?:_CMD)?(?:_RET)?\s*\(\s*)(\w+)|ImportConsoleCommand\("(\w+)"'
    )
    return {
        i: name or "con_" + console
        for i, (name, console) in enumerate(re.findall(pattern, text), 0x1400)
    }


def tables(x, o):
    old = (x / "obse/obse/CommandTable.cpp").read_text("latin1")
    new = (o / "obse64/CommandTable.cpp").read_text("latin1")
    classic = registrations(
        old.split("PadTo(kObseOpCodeStart);")[1].split("#ifdef _DEBUG")[0]
    )
    remaster = registrations(new.split("void AddScriptCommands()")[1])
    if not remaster or any(classic[k] != v for k, v in remaster.items()):
        raise ValueError("Check upstream registration order")
    return classic, remaster


class Image:
    def __init__(self, path):
        self.data = path.read_bytes()
        (pe,) = unpack_from("<I", self.data, 60)
        count, size = unpack_from("<H12xH", self.data, pe + 6)
        self.wide = unpack_from("<H", self.data, pe + 24)[0] == 0x20B
        (self.base,) = unpack_from(
            "<Q" if self.wide else "<I", self.data, pe + (48 if self.wide else 52)
        )
        self.sections = [
            unpack_from("<III", self.data, pe + 24 + size + 40 * i + 12)
            for i in range(count)
        ]

    def offset(self, va):
        for rva, size, raw in self.sections:
            delta = va - self.base - rva
            if 0 <= delta < size:
                return raw + delta
        raise ValueError(f"unmapped address {va:x}")

    def string(self, va):
        if not va:
            return ""
        off = self.offset(va)
        return self.data[off : self.data.index(0, off)].decode("latin1")

    def condition(self, opcode):
        if not self.wide or not 0x1000 <= opcode < 0x1172:
            raise ValueError(f"Unknown condition {opcode:x}")
        address = self.base + 0x8FBA4A0 + (opcode - 0x1000) * 80 + 64
        (pointer,) = unpack_from("<Q", self.data, self.offset(address))
        if not pointer:
            raise ValueError(f"Missing condition handler {opcode:x}")
        return f"0x{pointer:X}"

    def vanilla(self):
        start, stride, count = (
            (0x8FBA4A0, 80, 370) if self.wide else (0x70C8C0, 40, 369)
        )
        for i in range(count):
            offset = self.offset(self.base + start + i * stride)
            a, b, op = unpack_from("<QQI" if self.wide else "<III", self.data, offset)
            (execute,) = unpack_from(
                "<Q" if self.wide else "<I",
                self.data,
                offset + (48 if self.wide else 24),
            )
            yield op, self.string(a), self.string(b), execute


def definitions(x):
    labels = {}
    files = {}
    for path in sorted((x / "obse/obse").glob("*.cpp")):
        text = re.sub(
            r"//[^\n]*|/\*.*?\*/", "", path.read_text("latin1"), flags=re.DOTALL
        )
        for key, long, short in re.findall(
            r'CommandInfo\s+kCommandInfo_(\w+)\s*=\s*\{\s*"(\w+)"\s*,\s*"(\w*)"', text
        ):
            labels[key] = (long, short)
        for key, short in re.findall(r"DEFINE_\w*ALT\w*\(\s*(\w+)\s*,\s*(\w+)", text):
            labels[key] = (key, short)
        for key in re.findall(
            r"(?:CommandInfo\s+kCommandInfo_|DEFINE_\w+\(\s*|bool\s+Cmd_)(\w+)", text
        ):
            files[key.removesuffix("_Execute")] = path.stem.removeprefix("Commands_")
    return labels, files
