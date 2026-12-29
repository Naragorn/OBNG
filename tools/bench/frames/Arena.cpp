// Optional xOBSE fixture for obng-armed-arena.txt, never part of OBNG.
// No engine writes or hooks. Issue ordinary console commands on an xOBSE
// game-thread task once, before the measurement window.
#include <windows.h>
#include <cstddef>
#include <cstdio>
#include <cstring>

#include "ArenaLogic.h"
#include "Memory.h"
#include "PluginEntry.h"

namespace {
using namespace obng::plugin;
using namespace obng::bench::arena;

// xOBSE PluginAPI.h and Tasks.h, also used in OBVR ConsoleLine.cpp.
struct Api {
    ExtenderInterfaceHead head;
    bool (*registerCommand)(void*);
    void (*setBase)(Id);
    void* (*query)(Id);
};
struct Console {
    Id version;
    bool (*line)(const char*);
    bool (*on)(const char*, void*, bool);
};
struct Tasks {
    void* (*add)(void (*)());
};
static_assert(offsetof(Api, query) == 24 && offsetof(Console, on) == 8);
Console* console{};
Trigger trigger{};
Id expected{};

// PC1.2.1 TESObjectCELL::RunScripts (0x004CB8C0), TESForm (0x0046B250)
// and OBVR GameAddresses. Form ID at 0x0046B2CD, base at 0x004D9B40,
// type and parent at 0x004D71AF and 0x004D7222. The debug display reads
// targeting at 0x0061EBFE, also named in CombatController.cpp.
constexpr Id kLock = 0x00B35C80, kEnter = 0x00496EA0, kLeave = 0x00496F50;
constexpr Id kPlayer = 0x00B333C4, kTargeting = 0x00B3B90C, kLookup = 0x0046B250;
constexpr Id kCell = 0x00037867, kBandit = 0x00069AD1;  // stock Oblivion.esm
struct Reference {
    Id table, type, flags, form, skip[3], base, data[8], cell;
};
struct Cell {
    Id pad[18], entry, next;
};
static_assert(offsetof(Reference, type) == 4 && offsetof(Reference, form) == 0x0C);
static_assert(offsetof(Reference, base) == 0x1C && offsetof(Reference, cell) == 0x40);
static_assert(offsetof(Cell, entry) == 0x48 && offsetof(Cell, next) == 0x4C);

Id Read(Id base, Id offset = 0) {
    Id out;
    std::memcpy(&out, reinterpret_cast<void*>(base + offset), sizeof(out));
    return out;
}

struct Port {
    Id Arena() const {
        const Id player = Read(kPlayer);
        const Id cell = player ? Read(player, offsetof(Reference, cell)) : 0;
        return cell && Read(cell, offsetof(Reference, form)) == kCell ? cell : 0;
    }
    void Lock(Id cell) const { reinterpret_cast<void(__thiscall*)(Id, Id)>(kEnter)(kLock, cell); }
    void Unlock(Id cell) const { reinterpret_cast<void(__thiscall*)(Id, Id)>(kLeave)(kLock, cell); }
    Id Head(Id cell) const { return cell + offsetof(Cell, entry); }
    Id Entry(Id node) const { return Read(node); }
    Id Next(Id node) const { return Read(node, offsetof(Cell, next) - offsetof(Cell, entry)); }
    Id Bandit(Id ref, Id cell) const {
        if (!ref || (Read(ref, offsetof(Reference, type)) & 255) != 0x32 ||
            Read(ref, offsetof(Reference, cell)) != cell) return 0;
        const Id base = Read(ref, offsetof(Reference, base));
        if (!base || Read(base, offsetof(Reference, form)) != kBandit) return 0;
        const Id id = Read(ref, offsetof(Reference, form));
        return id >= 0xFF000000 ? id : 0;
    }
    Id Lookup(Id id) const { return reinterpret_cast<Id(__cdecl*)(Id)>(kLookup)(id); }
    bool Command(Id ref) const { return console->on("StartCombat player", reinterpret_cast<void*>(ref), true); }
};

void Run() {
    if (trigger.fired) return;
    const auto targeting = Read(kTargeting);
    if (!trigger.armed && !targeting) return;
    const auto now = GetTickCount();
    if (!trigger.Due(targeting, now)) return;
    Port port;
    const auto result = expected == 64 ? Start<64>(port) : Start(port);
    LARGE_INTEGER tick;
    QueryPerformanceCounter(&tick);
    if (auto* f = std::fopen("OBNGArena.log", "w")) {
        std::fprintf(f, "status=%u visited=%u found=%u sent=%u acknowledged=%u before=%u after=%u elapsed_ms=%u expected=%u tick=%lld\n",
                     static_cast<unsigned>(result.status), result.visited, result.found, result.sent,
                     result.acknowledged, targeting, Read(kTargeting), static_cast<unsigned>(now - trigger.start),
                     expected, tick.QuadPart);
        std::fclose(f);
    }
}

bool Flag(const char* name) {
    char value[2]{};
    return GetEnvironmentVariableA(name, value, sizeof(value)) == 1 && value[0] == '1';
}

Id Size() {
    if (Flag("OBNG_ARENA_WAKE")) return kCount;
    char value[3]{};
    return GetEnvironmentVariableA("OBNG_ARENA_WAKE", value, sizeof(value)) == 2 &&
           std::strcmp(value, "64") == 0 ? 64 : 0;
}

bool Supported(const Api* api) {
    constexpr UInt8 enter[]{0x83, 0xEC, 8, 0x53, 0x55, 0x56, 0x8B, 0xF1, 0x57};
    constexpr UInt8 leave[]{0x83, 0xEC, 8, 0x53, 0x56, 0x8B, 0xF1, 0x57};
    constexpr UInt8 lookup[]{0x51, 0x8B, 0x4C, 0x24, 8, 0x8D, 4, 0x24, 0x50};
    return api && !api->head.isEditor && api->head.obseVersion >= 22 && api->query &&
           api->head.oblivionVersion == kOblivionVersion_1_2_416 &&
           GetEnvironmentVariableA("OBVR_HARNESS", nullptr, 0) &&
           Flag("OBNG_FRAME_TRACE") && Size() != 0 &&
           reinterpret_cast<Id>(GetModuleHandleA(nullptr)) == 0x00400000 &&
           Verify(kEnter, enter, sizeof(enter)) && Verify(kLeave, leave, sizeof(leave)) &&
           Verify(kLookup, lookup, sizeof(lookup));
}
}  // namespace

extern "C" __declspec(dllexport) bool OBSEPlugin_Query(const Api* api, obng::plugin::PluginInfo* info) {
    *info = {obng::plugin::kInfoVersion, "OBNGArena", 1};
    return Supported(api);
}

extern "C" __declspec(dllexport) bool OBSEPlugin_Load(const Api* api) {
    if (!Supported(api) || console) return false;
    expected = Size();
    if (!expected) return false;
    auto* tasks = static_cast<Tasks*>(api->query(8));
    console = static_cast<Console*>(api->query(0));
    return console && console->version >= 2 && console->on && tasks && tasks->add && tasks->add(&Run);
}
