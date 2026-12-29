// Diagnostic for exclusive harness runs only. No plugin or frame trace
// dependencies in the event path. Never use these runs to compare speed.
#include <windows.h>
#include <intrin.h>
#include <cstddef>
#include <cstdio>
#include <cstring>

#include "HeapLive.h"
#include "RootProbe.h"
#include "EntryDetour.h"
#include "HeapRegion.h"
#include "Memory.h"
#include "PluginEntry.h"

namespace {
using namespace obng::plugin;
using namespace obng::bench::heap;
using Region = probe::HeapRegion;
namespace scopes = obng::bench::scopes;
namespace roots = obng::bench::root_probe;
bool actors{};
H focus{};

// Steam 1.2.416, PC1.2.1 MemoryHeap and the FormHeap wrapper 0x00401F00.
// Allocate 0x00401AA0 returns with ret 8. Free 0x00401D40 with ret 4.
// The wrapper pushes flag and size, loads this = 0x00B02020 and calls
// Allocate at 0x00401F0C. Its caller's return address is three words up.
constexpr H kAlloc = 0x00401AA0, kFree = 0x00401D40, kHeap = 0x00B02020, kWrapper = 0x00401F00;
constexpr UInt8 allocBytes[]{0x56, 0x8B, 0xF1, 0x83, 0x7E, 0x0C, 0};
constexpr UInt8 freeBytes[]{0x56, 0x57, 0x8B, 0x7C, 0x24, 0x0C};
constexpr UInt8 wrapperBytes[]{0x8B, 0x44, 0x24, 4, 0x6A, 1, 0x50, 0xB9, 0x20, 0x20, 0xB0, 0,
                               0xE8, 0x8F, 0xFB, 0xFF, 0xFF, 0xC3};
using AllocFn = H(__thiscall*)(H, H, H);
using FreeFn = void(__thiscall*)(H, H);
AllocFn originalAlloc{};
FreeFn originalFree{};
std::atomic<bool> enabled{};
Live<> live;
Totals<> totals;
std::FILE* file{};
HANDLE timer{};

bool InHeap(H heap, H pointer) {
    if (heap != kHeap || !pointer) return false;
    const auto* region = reinterpret_cast<const Region*>(kHeap + Region::kOffset);
    return Inside(region->base, region->size, pointer);
}

__declspec(noinline) H __fastcall Acquire(H heap, H, H size, H flag) {
    const auto* ret = static_cast<const H*>(_AddressOfReturnAddress());
    const H caller = *ret == kWrapper + sizeof(wrapperBytes) - 1 ? ret[3] : *ret;
    const auto pointer = originalAlloc(heap, size, flag);
    if (enabled.load(std::memory_order_relaxed) && InHeap(heap, pointer)) {
        live.Acquire(pointer, actors ? Key(true, scopes::active, caller, focus) : caller, size);
    }
    return pointer;
}

void __fastcall Retire(H heap, H, H pointer) {
    if (roots::enabled && heap == kHeap && pointer) roots::Retire(pointer);
    if (enabled.load(std::memory_order_relaxed) && InHeap(heap, pointer)) live.Retire(pointer);
    originalFree(heap, pointer);
}

void CALLBACK Collect(void*, BOOLEAN) {
    if (!enabled.load(std::memory_order_acquire)) return;
    LARGE_INTEGER start, end;
    if (roots::enabled) roots::Collect();
    QueryPerformanceCounter(&start);
    std::memset(&totals, 0, sizeof(totals));
    live.Snapshot([](H caller, H size) { totals.Add(caller, size); });
    Region heap;
    std::memcpy(&heap, reinterpret_cast<const void*>(kHeap + Region::kOffset), sizeof(heap));
    QueryPerformanceCounter(&end);
    std::fprintf(file, "begin %lld %lld %u %u %u %u %u %u %u %u %u %u %llu\n",
                 start.QuadPart, end.QuadPart, heap.base, heap.size, heap.top, heap.peak, heap.blocks,
                 heap.freeCount, live.lost.load(), live.unmatched.load(), totals.lost, totals.count, totals.bytes);
    for (const auto& site : totals.sites) {
        if (site.caller) std::fprintf(file, "%08X %u %llu\n", site.caller, site.count, site.bytes);
    }
    std::fputs("end\n", file);
    if (std::fflush(file) || std::ferror(file)) enabled.store(false);
}

template <class Fn, class Replacement, std::size_t N>
bool Prepare(H site, const UInt8 (&bytes)[N], Fn& original, Replacement replacement, UInt8 (&patch)[N]) {
    constexpr H capacity = 32;
    auto* entry = static_cast<UInt8*>(AllocExecutable(capacity));
    if (!entry || !BuildEntryTrampoline(entry, capacity, reinterpret_cast<H>(entry), site, bytes, N) ||
        BuildEntryPatch(patch, N, site, reinterpret_cast<H>(replacement), N) != N) return false;
    if (!FlushInstructionCache(GetCurrentProcess(), entry, capacity)) return false;
    original = reinterpret_cast<Fn>(entry);
    return true;
}

bool AddScopes() {
    using namespace scopes;
    UInt8 a[sizeof(attachBytes)], b[sizeof(loadBytes)], c[sizeof(cloneBytes)];
    if (!Prepare(kAttach, attachBytes, scopes::attach, &scopes::Attach, a) ||
        !Prepare(kLoad, loadBytes, scopes::load, &scopes::Load, b) ||
        !Prepare(kClone, cloneBytes, scopes::clone, &scopes::Clone, c)) return false;
    return SafeWrite(kAttach, a, sizeof(a)) && SafeWrite(kLoad, b, sizeof(b)) && SafeWrite(kClone, c, sizeof(c));
}

bool Supported(const ExtenderInterfaceHead* api) {
    char value[2]{};
    return api && !api->isEditor && api->oblivionVersion == kOblivionVersion_1_2_416 &&
           GetEnvironmentVariableA("OBVR_HARNESS", nullptr, 0) &&
           GetEnvironmentVariableA("OBNG_HEAP_SITES", value, sizeof(value)) == 1 && value[0] == '1' &&
           reinterpret_cast<H>(GetModuleHandleA(nullptr)) == 0x00400000 &&
           Verify(kAlloc, allocBytes, sizeof(allocBytes)) && Verify(kFree, freeBytes, sizeof(freeBytes)) &&
           Verify(kWrapper, wrapperBytes, sizeof(wrapperBytes));
}
}  // namespace

extern "C" __declspec(dllexport) bool OBSEPlugin_Query(const obng::plugin::ExtenderInterfaceHead* api,
                                                      obng::plugin::PluginInfo* info) {
    *info = {obng::plugin::kInfoVersion, "OBNGHeap", 1};
    return Supported(api);
}

extern "C" __declspec(dllexport) bool OBSEPlugin_Load(const obng::plugin::ExtenderInterfaceHead* api) {
    if (!Supported(api) || file) return false;
    char value[9]{};
    const auto flag = GetEnvironmentVariableA("OBNG_HEAP_ACTORS", value, sizeof(value));
    focus = Focus(value, flag);
    actors = focus || (flag == 1 && value[0] == '1');
    if (flag && (!actors || !scopes::Compatible(Verify))) return false;
    const auto observe = GetEnvironmentVariableA("OBNG_HEAP_ROOTS", value, sizeof(value));
    if (observe && (!actors || observe != 1 || value[0] != '1')) return false;
    const auto owners = GetEnvironmentVariableA("OBNG_HEAP_OWNERS", value, sizeof(value));
    if (owners && (!focus || !observe || owners != 1 || value[0] != '1')) return false;
    UInt8 allocPatch[sizeof(allocBytes)], freePatch[sizeof(freeBytes)];
    if (!Prepare(kAlloc, allocBytes, originalAlloc, &Acquire, allocPatch) ||
        !Prepare(kFree, freeBytes, originalFree, &Retire, freePatch)) return false;
    file = std::fopen("OBNGHeap.log", "w");
    if (!file) return false;
    // Once either entry can reach this DLL, keep it loaded even after
    // partial installation. Disabled wrappers only call their trampolines.
    if (focus) std::fprintf(file, "focus-sites %08X\n", focus);
    else if (actors) std::fputs("actor-scopes\n", file);
    if ((actors && !AddScopes()) || (observe && !roots::Install()) ||
        (owners && !obng::bench::owner_probe::Install(focus)) ||
        !SafeWrite(kFree, freePatch, sizeof(freePatch)) ||
        !SafeWrite(kAlloc, allocPatch, sizeof(allocPatch)) ||
        !CreateTimerQueueTimer(&timer, nullptr, &Collect, nullptr, 3000, 3000, WT_EXECUTEINTIMERTHREAD)) {
        std::fputs("disabled\n", file);
        std::fflush(file);
        return true;
    }
    enabled.store(true, std::memory_order_release);
    return true;
}
