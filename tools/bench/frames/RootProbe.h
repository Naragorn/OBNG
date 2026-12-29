// Harness-only release-site observation. Keep this out of every player DLL.
#pragma once

#include <windows.h>
#include <cstdio>

#include "ActorScopePort.h"
#include <array>
#include "Memory.h"
#include "RootHistory.h"
#include "OwnerProbe.h"

namespace obng::bench::root_probe {
using namespace obng::plugin;
using roots::Id;
using roots::Tick;

// TESObjectREFR::Set3D 0x004E0F80, PC1.2.1 and stock instructions.
// At 0x004E135E ESI is [EBP+3C], the current model. EBP is the reference.
// 0x004E1368 takes the address of +4 and invokes the PE import for
// InterlockedDecrement. The original branch handles destruction at zero.
constexpr Id kRelease = 0x004E1368, kImport = 0x00A2807C;
constexpr UInt8 before[]{0x8B, 0x75, 0x3C, 0x83, 0xC4, 4, 0x85, 0xF6, 0x74, 0x23};
constexpr UInt8 release[]{0x8D, 0x46, 4, 0x50, 0xFF, 0x15, 0x7C, 0x80, 0xA2, 0};
constexpr UInt8 after[]{0x85, 0xC0, 0x75, 0x0E, 0x85, 0xF6, 0x74, 0x0A, 0x8B, 0x16,
                        0x8B, 2, 0x6A, 1, 0x8B, 0xCE, 0xFF, 0xD0, 0xC7, 0x45, 0x3C, 0, 0, 0, 0};
struct Object { Id table; LONG references; };
static_assert(offsetof(Object, references) == 4 && sizeof(Object) == 8);
using Decrement = LONG(WINAPI*)(volatile LONG*);

inline roots::History<> history;
inline std::FILE* logFile{};
inline bool enabled{};

inline Tick Now() {
    LARGE_INTEGER tick;
    QueryPerformanceCounter(&tick);
    return static_cast<Tick>(tick.QuadPart);
}

inline void Loaded(Id id, Id object) {
    history.Remember(object, id, Now());
    if (owner_probe::focus == id) owner_probe::target.Start(object + offsetof(Object, references));
}

inline LONG __fastcall Observe(Id ref, Id object) {
    const Id id = scopes::Actor(ref);
    const auto token = id ? history.Remember(object, id, 0) : 0;
    auto* const field = reinterpret_cast<volatile LONG*>(object + offsetof(Object, references));
    // Keep the original return site visible to the optional owner trace.
    const auto remaining = owner_probe::focus
        ? owner_probe::Apply(owner_probe::remove, field, -1, kRelease + sizeof(release))
        : (*reinterpret_cast<Decrement*>(kImport))(field);
    if (token) history.Drop(token, remaining, Now());
    return remaining;
}

// mov ecx, ebp / mov edx, esi / call rel32 / nop. The fastcall returns
// the original count in EAX and consumes no stack arguments.
constexpr auto DropCall(Id site, Id target) {
    const Id d = target - (site + 9);
    return std::array<UInt8, sizeof(release)>{0x8B, 0xCD, 0x8B, 0xD6, 0xE8, static_cast<UInt8>(d),
        static_cast<UInt8>(d >> 8), static_cast<UInt8>(d >> 16), static_cast<UInt8>(d >> 24), 0x90};
}
static_assert(DropCall(0x1000, 0xABCD3354) ==
              std::array<UInt8, 10>{0x8B, 0xCD, 0x8B, 0xD6, 0xE8, 0x4B, 0x23, 0xCD, 0xAB, 0x90});
static_assert(DropCall(0x1000, 0x1000) ==
              std::array<UInt8, 10>{0x8B, 0xCD, 0x8B, 0xD6, 0xE8, 0xF7, 0xFF, 0xFF, 0xFF, 0x90});

inline bool Install() {
    if (!Verify(kRelease - sizeof(before), before, sizeof(before)) ||
        !Verify(kRelease, release, sizeof(release)) ||
        !Verify(kRelease + sizeof(release), after, sizeof(after))) return false;
    const auto code = DropCall(kRelease, reinterpret_cast<Id>(&Observe));
    logFile = std::fopen("OBNGRoots.log", "w");
    if (!logFile || !SafeWrite(kRelease, code.data(), sizeof(release))) return false;
    scopes::loaded = &Loaded;
    enabled = true;
    return true;
}

inline void Retire(Id object) {
    if (owner_probe::focus) owner_probe::target.Retire(object + offsetof(Object, references));
    history.Free(object, Now);
}

inline void Collect() {
    if (owner_probe::focus) owner_probe::Collect();
    std::fprintf(logFile, "begin %llu %u %u %u\n", Now(), history.lost.load(), history.conflicts.load(),
                 history.duplicateDrops.load());
    history.Snapshot([](Id generation, roots::Record v) {
        std::fprintf(logFile, "%u %08X %llu %llu %d %llu\n",
                     generation, v.form, v.created, v.drop, v.remaining, v.freed);
    });
    std::fputs("end\n", logFile);
    std::fflush(logFile);
}
}  // namespace obng::bench::root_probe
