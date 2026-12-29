// Harness-only, first loaded instance of one selected actor. The engine
// still executes exactly one original interlocked operation for every call.
#pragma once

#include <windows.h>
#include <intrin.h>
#include <cstdio>

#include "Memory.h"
#include "OwnerTrace.h"

namespace obng::bench::owner_probe {
using namespace obng::plugin;
using owners::Id;
using Counter = LONG(WINAPI*)(volatile LONG*);
// Steam PE imports, also verified by LockProbe and the reference changes
// in TESObjectREFR::Set3D 0x004E0F80. No DLL imports are redirected.
constexpr Id kAddSlot = 0x00A28078, kRemoveSlot = 0x00A2807C;
inline Counter add{}, remove{};
inline owners::Trace<> trace;
inline owners::Target target;
inline Id focus{};
inline std::FILE* logFile{};

inline owners::Tick Now() {
    LARGE_INTEGER tick;
    QueryPerformanceCounter(&tick);
    return static_cast<owners::Tick>(tick.QuadPart);
}

inline LONG Apply(Counter fn, volatile LONG* field, int delta, Id caller) {
    if (!target.Matches(reinterpret_cast<Id>(field))) return fn(field);
    const auto token = trace.Reserve();
    const auto result = fn(field);
    trace.Publish(token, {Now(), caller, GetCurrentThreadId(), delta, result});
    return result;
}

__declspec(noinline) inline LONG WINAPI Increment(volatile LONG* field) {
    return Apply(add, field, 1, reinterpret_cast<Id>(_ReturnAddress()));
}

__declspec(noinline) inline LONG WINAPI Decrement(volatile LONG* field) {
    return Apply(remove, field, -1, reinterpret_cast<Id>(_ReturnAddress()));
}

inline bool Install(Id actor) {
    const auto module = GetModuleHandleA("kernel32.dll");
    if (!actor || !module) return false;
    add = *reinterpret_cast<Counter*>(kAddSlot);
    remove = *reinterpret_cast<Counter*>(kRemoveSlot);
    if (!add || !remove ||
        reinterpret_cast<Id>(add) != reinterpret_cast<Id>(GetProcAddress(module, "InterlockedIncrement")) ||
        reinterpret_cast<Id>(remove) != reinterpret_cast<Id>(GetProcAddress(module, "InterlockedDecrement")))
        return false;
    logFile = std::fopen("OBNGOwners.log", "w");
    if (!logFile) return false;
    const Id up = reinterpret_cast<Id>(&Increment), down = reinterpret_cast<Id>(&Decrement);
    if (!SafeWrite(kAddSlot, &up, sizeof(up)) || !SafeWrite(kRemoveSlot, &down, sizeof(down))) return false;
    std::fprintf(logFile, "actor %08X\n", actor);
    focus = actor;
    return true;
}

inline void Collect() {
    const auto drained = trace.Drain([](Id n, owners::Event e) {
        std::fprintf(logFile, "%u %llu %08X %u %d %d\n", n, e.tick, e.caller, e.thread, e.delta, e.count);
    });
    std::fprintf(logFile, "scan %llu %u %u\n", Now(), drained, trace.Total());
    std::fflush(logFile);
}
}  // namespace obng::bench::owner_probe
