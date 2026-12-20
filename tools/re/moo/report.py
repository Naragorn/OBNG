"""Generate Phase 0 tables for the pinned MOO 5.0.7 installation."""

import argparse
import csv
import hashlib
import re
from collections import Counter
from pathlib import Path

from audit import compiled, records, sources, tokens
from catalog import Image, definitions, tables


def closure(graph, roots):
    pending = list(roots)
    seen = set()
    while pending:
        item = pending.pop()
        if item not in seen:
            seen.add(item)
            pending.extend(graph[item] - seen)
    return seen


def callbacks(source):
    assigned = {}
    for line in source.splitlines():
        if match := re.match(r"\s*set\s+(\w+)\s+to\s+(\w+)", line, re.IGNORECASE):
            assigned[match[1].lower()] = match[2].lower()
        match = re.match(
            r'\s*Set(?:Menu)?EventHandler\s+"([^"]+)"\s+(\w+)((?:\s+\d+)*)',
            line,
            re.IGNORECASE,
        )
        if match:
            name = match[2].lower()
            yield match[1] + match[3], assigned.get(name, name)


def discrepancies(words, hits, names, aliases):
    source = Counter(aliases[w] for w in words if w in aliases)
    bytecode = Counter()
    for op, n in hits.items():
        name = names[op]
        if not name.startswith("Internal_"):
            bytecode[name.lower()] += n
    return bytecode - source, source - bytecode


def write(folder, name, headers, rows):
    with (folder / (name + ".csv")).open("w", encoding="utf-8", newline="") as f:
        out = csv.writer(f, lineterminator="\n")
        out.writerow(headers.split())
        out.writerows(rows)


def category(module, key):
    if (
        module in {"General", "Array"}
        or key.startswith("sv_")
        or key
        in {
            "CharToAscii",
            "AsciiToChar",
            "ToNumber",
            "GetOBSERevision",
            "IsPluginInstalled",
        }
    ):
        return "runtime"
    if module in {"Console", "Script", "PluginManager"} or key in {
        "GetGameLoaded",
        "GetGameRestarted",
        "IsModLoaded",
        "FileExists",
        "GetModIndex",
        "GetSourceModIndex",
        "GetNthModName",
    }:
        return "integration"
    if module in {"Menu", "TextInput", "Input"} or key in {
        "MessageEX",
        "MessageBoxEX",
        "con_ToggleMapMarkers",
    }:
        return "ui"
    if module in {"Inventory", "InventoryRef", "LeveledList", "MiscForms"}:
        return "items"
    if module in {"Magic", "MagicEffect", "ActiveEffect"}:
        return "magic"
    if module in {"MiscReference", "Cell", "Weather", "Physics", "PathGrid"}:
        return "world"
    if module in {
        "Actor",
        "ActorValue",
        "Player",
        "Race",
        "Class",
        "AI",
        "Creature",
        "CombatStyle",
        "Faction",
    }:
        return "actors"
    return "other-engine"


def catalog(args):
    old = list(Image(args.game / "Oblivion.exe").vanilla())
    image = Image(args.remastered)
    new = list(image.vanilla())
    if len(new) != 370 or any(
        a[:3] != b[:3] or a[0] != 4096 + i for i, (a, b) in enumerate(zip(old, new))
    ):
        raise ValueError("Check vanilla command tables")
    native = {i: f"0x{execute:X}" for i, _, _, execute in new if execute}
    names = {i: n for i, n, short, e in old}
    aliases = {short.lower(): n.lower() for i, n, short, e in old if short}
    status = {i: "native" for i in names}
    modules = {i: "TES4" for i in names}
    classic, ported = tables(args.xobse, args.obse64)
    labels, files = definitions(args.xobse)
    for i, key in classic.items():
        name, short = labels.get(key, (key, ""))
        if short:
            aliases[short.lower()] = name.lower()
        names[i] = name
        modules[i] = files.get(key, "console import")
        status[i] = "registered" if i in ported else category(modules[i], key)
    log = (args.game / "obse.log").read_text("latin1")
    block = re.search(
        r"checking plugin [^\n]*\\MenuQue\.dll\s+(.*?)OBSE_Kyoma_MenuQue \w+\) loaded correctly",
        log,
        re.DOTALL | re.IGNORECASE,
    )
    if not block:
        raise ValueError("Need a classic obse.log with MenuQue registrations")
    for n, v in re.findall(r"RegisterCommand (\w+) \((\w+)\)", block[1]):
        i = int(v, 16)
        names[i], modules[i], status[i] = n, "MenuQue", "menuque"
    # Two distinct expression operands in MOOMenumode1023ControllerFunctionScript, in source order.
    for i, n in [(0x28D5, "XXNIsGamepadConnected"), (0x28D0, "XXNIsGamepadKeyPressed")]:
        names[i], modules[i], status[i] = n, "NorthernUI", "controller"
    aliases.update({n.lower(): n.lower() for n in names.values()})
    return names, aliases, status, modules, native, image


def analyze(scripts, names, aliases):
    graph, hits, handlers, leftovers = {}, {}, {}, {}
    for s in scripts:
        key = (
            s.name.lower() if s.tag == "SCPT" else f"{s.tag}-{s.form:08X}-{len(graph)}"
        )
        if key in graph or not s.code or not s.source:
            raise ValueError(f"duplicate or empty script {key}")
        counts = compiled(s.code, s.ref_count)
        missing, surplus = discrepancies(tokens(s.source), counts, names, aliases)
        if missing:
            raise ValueError(f"{key} unmatched compiled commands {missing}")
        cleaned = re.sub(r'"[^"\r\n]*"|;[^\r\n]*', " ", s.source)
        targets = re.findall(r"\bcall\s+(\w+)", cleaned.lower())
        if len(targets) != counts[0x1883]:
            raise ValueError(f"{key} indirect or unresolved call")
        hits[key] = counts
        graph[key] = set(targets)
        handlers[key] = list(callbacks(s.source))
        if len(handlers[key]) != counts[0x1975] + counts[0x26B6]:
            raise ValueError(f"{key} unresolved event")
        leftovers[key] = surplus
    closure(graph, graph)
    return graph, hits, handlers, leftovers


def pack(counts):
    return " ".join(f"{i:04X}={counts[i]}" for i in sorted(counts))


def known(op, status):
    return status[op] in {"native", "registered"}


def script_tables(out, scripts, graph, hits, leftovers, status):
    index = dict(zip(graph, scripts, strict=True))
    independent, embedded = [], []
    for key in sorted(index):
        s = index[key]
        targets = " ".join(sorted(f"{index[t].form:08X}" for t in graph[key]))
        flags = " ".join(f"{k}={n}" for k, n in sorted(leftovers[key].items()))
        role = {0: "object", 1: "quest", 256: "magic"}[s.kind]
        if re.search(r"(?im)^\s*begin\s+_?function\b", s.source):
            if s.code[4:6] != b"\x10\0" or s.code[8:10] != b"\x07\0":
                raise ValueError(f"{key} function block mismatch")
            role += " function"
        missing = sum(not known(i, status) for i in hits[key])
        row = [
            s.tag,
            f"{s.form:08X}",
            s.name,
            role,
            len(s.code),
            missing,
            pack(hits[key]),
            targets,
            flags,
        ]
        (independent if s.tag == "SCPT" else embedded).append(row)
    heads = "record form editor_id role bytes absent_unique opcounts direct_targets source_surplus"
    for i in range(0, len(independent), 950):
        write(out, f"scripts-{i // 950 + 1}", heads, independent[i : i + 950])
    write(out, "embedded", heads, embedded)


def command_table(out, scpt, hits, names, modules, status, native):
    standalone = Counter(i for k in scpt for i in hits[k].elements())
    embedded = Counter(i for k in hits.keys() - scpt for i in hits[k].elements())
    coverage = Counter(i for k in scpt for i in hits[k])
    rows = []
    for i in sorted(standalone.keys() | embedded.keys()):
        if status[i] == "native" and i not in native:
            raise ValueError(f"{names[i]} missing native handler")
        rows.append(
            [
                f"{i:04X}",
                names[i],
                modules[i],
                status[i],
                native.get(i, ""),
                coverage[i],
                standalone[i],
                embedded[i],
            ]
        )
    write(
        out,
        "commands",
        "opcode name module workstream remaster_execute_va scpt_scripts scpt_sites embedded_sites",
        rows,
    )


def complete(graph, eligible):
    """Retain a cycle only if all its outgoing dependencies are covered."""
    while True:
        valid = {k for k in eligible if graph[k] <= eligible}
        if valid == eligible:
            return valid
        eligible = valid


def coverage(out, scpt, graph, hits, status):
    rows = []
    used = set().union(*(hits[k] for k in scpt))
    available = set()
    for part in [
        "native registered",
        "runtime",
        "integration",
        "items",
        "actors",
        "world",
        "magic",
        "other-engine",
        "ui menuque",
        "controller",
    ]:
        available.update(i for i in used if status[i] in part.split())
        direct = {k for k in scpt if hits[k].keys() <= available}
        rows.append([part, len(available), len(direct), len(complete(graph, direct))])
    write(
        out, "coverage", "add cumulative_opcodes direct_scripts including_callees", rows
    )


def matrix(out, graph, hits, status, groups):
    categories = sorted({status[i] for counts in hits.values() for i in counts})
    columns = " ".join(categories)
    rows = []
    for label, roots in groups:
        keys = closure(graph, roots)
        ops = set().union(*(hits[k] for k in keys))
        absent = sorted(i for i in ops if not known(i, status))
        totals = Counter(status[i] for i in ops)
        rows.append(
            [
                label,
                len(roots),
                len(keys),
                len(ops),
                len(absent),
                *(totals[c] for c in categories),
                " ".join(f"{i:04X}" for i in absent),
            ]
        )
    write(
        out,
        "matrix",
        f"scope roots scripts commands absent {columns} absent_opcodes",
        rows,
    )


def groups_for(index, attached, handlers, ini_targets):
    yield "All scripts", set(index)
    yield "SCPT", {k for k, s in index.items() if s.tag == "SCPT"}
    yield "Outpost pilot", {"moooutpostchecktileemptytosidesfunctionscript"}
    yield "Load function", {"moogetgameloadedfunctionscript"}
    yield "Startup UI", {"moogetgameloadeduifunctionscript"}
    yield "INI stage targets", ini_targets
    events = {t for pairs in handlers.values() for _, t in pairs}
    yield "Event callbacks", events
    roots = set().union(
        *attached.values(), events, {k for k, s in index.items() if s.tag != "SCPT"}
    )
    yield "Attachments + embedded + callbacks", roots
    for k, s in index.items():
        if s.tag == "SCPT" and s.kind == 1:
            yield "Quest " + s.name, {k}
    for t, keys in sorted(attached.items()):
        yield "Attached " + t, keys
    for tag in ("INFO", "QUST"):
        yield "Embedded " + tag, {k for k, s in index.items() if s.tag == tag}
    for pairs in handlers.values():
        for event, t in pairs:
            yield event + " -> " + index[t].name, {t}
    for key in sorted(ini_targets):
        yield "INI " + index[key].name, {key}


def external(out, d, scripts, rows):
    from inventory import archives, batches, stage_targets

    files = list(batches(d, scripts))
    counts = Counter(i for *_, stages in files for i in stages.elements())
    keys = ["set", "setstage", "sv_construct", "getformfrommod"]
    write(
        out,
        "batch",
        "file referenced sha256 " + " ".join(keys) + " other",
        (
            [
                name,
                matched,
                digest,
                *(stats[k] for k in keys),
                " ".join(sorted(stats.keys() - set(keys))),
            ]
            for name, matched, digest, stats, stages in files
        ),
    )
    write(out, "archives", "file bytes entries extensions", archives(d))
    targets = dict(stage_targets(rows))
    if counts.keys() - targets.keys():
        raise ValueError("unresolved INI stage")
    write(
        out,
        "stages",
        "stage ini_sites function",
        ([i, counts[i], targets[i]] for i in sorted(targets)),
    )
    return {targets[i] for i in counts}


def checked(path, digest):
    if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
        raise ValueError(f"Different input {path}, recheck assumptions before running")


def run(args):
    from inventory import links, overlap

    d = args.game / "Data"
    esp = d / "Maskar's Oblivion Overhaul.esp"
    checked(esp, "705bff0d1c2405bb25a2b22201741ce6412ff97d9c452a5fa71dd82e14d98297")
    checked(
        args.game / "Oblivion.exe",
        "cc1cf6238ce86d255a9e9830a62e0fccd1030f5212b44fa05db27a4de19b8b11",
    )
    checked(
        args.remastered,
        "b7be7e6ebe9424f6fdf274f5e7a59372de103e043ab5b66c60e021c0c89df457",
    )
    checked(
        args.xobse / "obse/obse/CommandTable.cpp",
        "85bcc23169a3880b78335ed1e43b47f7150cf85887a0d4717b80bc7068a99729",
    )
    checked(
        args.obse64 / "obse64/CommandTable.cpp",
        "d02b6c1e70c684cf441af8dc0c6d51d42cefaf7935e260762f0c5a8fcb15dc9b",
    )
    names, aliases, status, modules, native, image = catalog(args)
    rows = list(records(esp.read_bytes()))
    scripts = list(sources(rows))
    graph, hits, handlers, leftovers = analyze(scripts, names, aliases)
    index = dict(zip(graph, scripts, strict=True))
    ids = {s.form: k for k, s in index.items() if s.tag == "SCPT"}
    attached, refs, conditions = links(rows, ids)
    for k, s in index.items():
        for target in graph[k] | {v for _, v in handlers[k]}:
            if index[target].form not in s.refs:
                raise ValueError(f"Missing SCRO {k} -> {target}")
    out = args.out
    out.mkdir(parents=True, exist_ok=True)
    remaster_data = args.remastered.parents[2] / "Content/Dev/ObvData/Data"
    for folder in (d, remaster_data):
        checked(
            folder / "Oblivion.esm",
            "a26e21ea8c3041f8737ffb3a266129dedb7f8a88590625ecfecd5eb7f66b4a70",
        )
    altar = remaster_data / "AltarESPMain.esp"
    checked(altar, "1771d044249ccf20577711a0d5692dce785812a761cb46d0ac345224af2060ca")
    base_refs = {f for values in refs.values() for f in values if f < 0x1000000}
    write(
        out,
        "masters",
        "record unique_script_refs also_in_altar",
        overlap(base_refs, (d / "Oblivion.esm").read_bytes(), altar.read_bytes()),
    )
    ini = external(out, d, scripts, rows)
    write(
        out,
        "conditions",
        "opcode name sites remaster_condition_va",
        (
            [f"{i:04X}", names[i], conditions[i], image.condition(i)]
            for i in sorted(conditions)
        ),
    )
    script_tables(out, scripts, graph, hits, leftovers, status)
    command_table(out, set(ids.values()), hits, names, modules, status, native)
    coverage(out, set(ids.values()), graph, hits, status)
    matrix(out, graph, hits, status, groups_for(index, attached, handlers, ini))
    print(
        len(ids),
        "standalone,",
        len(scripts) - len(ids),
        "embedded,",
        sum(sum(c.values()) for c in hits.values()),
        "command sites",
    )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ["game", "remastered", "xobse", "obse64", "out"]:
        parser.add_argument("--" + key, type=Path, required=True)
    run(parser.parse_args())
