// Harness-only main-thread timing for Classic. Keep the same observer when
// running without OBNG. This DLL is never part of the player build.
#include <windows.h>
#include <atomic>
#include <cstddef>
#include <cstring>

#include "CodeWriter.h"
#include "Memory.h"
#include "PluginEntry.h"
#include "SceneCounts.h"
#ifdef OBNG_FRAME_GRASS
#include <d3d9.h>
#include "GrassSurvey.h"
#ifdef OBNG_FRAME_FIXED
#include <cstdio>
#include "GrassFixed.h"
#endif
#endif

namespace {
using namespace obng::plugin;
#ifdef OBNG_FRAME_GRASS
#include "GrassClassic.inc"
#endif

// Steam 1.2.0416, Main.cpp and re/functions/0x0040D800.md. Only the call
// inside Main::OnIdle, not the other render loops or the loading screen.
constexpr UInt32 kCall = 0x0040DF54, kSwap = 0x0040D4D0;
constexpr UInt32 kMenu = 0x00578F60;  // 0x0040D800 and OBVR GameAddresses.h
// CombatController.cpp and the shipped debug display at 0x0061EBF8/FE.
constexpr UInt32 kCombatants = 0x00B3B914, kTargeting = 0x00B3B90C;
constexpr UInt32 kFrames = 262144;

struct Frame {
    UInt64 begin, end;
    SInt32 targeting, combatants;
    UInt32 menu, reserved;
#ifdef OBNG_FRAME_SCENE
    obng::bench::scene::Counts scene;
#endif
};

struct Trace {
    char magic[8];
    UInt32 stride, capacity;
    UInt64 frequency;
    volatile LONG count, invalid;
    Frame frames[kFrames];
};
static_assert(offsetof(Frame, menu) == 24);
#ifdef OBNG_FRAME_SCENE
constexpr auto kMagic = "OBNGFR02";
static_assert(sizeof(Frame) == 48 && offsetof(Frame, scene) == 32);
#else
constexpr auto kMagic = "OBNGFR01";
static_assert(sizeof(Frame) == 32);
#endif
static_assert(offsetof(Trace, frames) == 32 && offsetof(Trace, count) == 24);
Trace* trace{};
std::atomic<DWORD> owner{};
static_assert(std::atomic<DWORD>::is_always_lock_free);

// xOBSE may load plugins on a different thread from Main::OnIdle.
bool OnLoopThread() {
    const auto id = GetCurrentThreadId();
    auto seen = owner.load(std::memory_order_relaxed);
    if (seen) return seen == id;
    return owner.compare_exchange_strong(seen, id, std::memory_order_relaxed);
}

UInt64 Now() {
    LARGE_INTEGER tick{};
    QueryPerformanceCounter(&tick);
    return tick.QuadPart;
}

void __fastcall Observe(UInt32 main, UInt32) {
    const auto swap = reinterpret_cast<void(__thiscall*)(UInt32)>(kSwap);
    const UInt64 begin = Now();
#ifdef OBNG_FRAME_GRASS
    classicgrass::begin(UInt64(trace->count)+1,begin);
#endif
    swap(main);
    const UInt64 end = Now();
    if (!OnLoopThread() || trace->count >= LONG(kFrames)) {
        InterlockedExchange(&trace->invalid, 1);
        return;
    }
    const LONG i = trace->count;
    const auto pc = *reinterpret_cast<const volatile SInt32*>(kTargeting);
    const auto all = *reinterpret_cast<const volatile SInt32*>(kCombatants);
    const bool menu = reinterpret_cast<bool(__cdecl*)()>(kMenu)();
#ifdef OBNG_FRAME_SCENE
    const auto counts = obng::bench::scene::Snapshot([](std::uint32_t address) {
        return *reinterpret_cast<const volatile std::uint32_t*>(address);
    });
    trace->frames[i] = {begin, end, pc, all, menu, 0, counts};
#else
    trace->frames[i] = {begin, end, pc, all, menu, 0};
#endif
    InterlockedExchange(&trace->count, i + 1);
}

// The runner can terminate the game without plugin shutdown. Publish each
// completed row in an already touched mapping. No file calls in Observe.
Trace* Open() {
    LARGE_INTEGER frequency{};
    if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0) return nullptr;
    HANDLE file = CreateFileA("OBNGFrames.log", GENERIC_WRITE | GENERIC_READ, FILE_SHARE_READ,
                              nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return nullptr;
    HANDLE mapping = CreateFileMappingA(file, nullptr, PAGE_READWRITE, 0, sizeof(Trace), nullptr);
    CloseHandle(file);
    if (!mapping) return nullptr;
    auto* out = static_cast<Trace*>(MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, sizeof(Trace)));
    CloseHandle(mapping);
    if (!out) return nullptr;
    std::memset(out, 0, sizeof(Trace));
    std::memcpy(out->magic, kMagic, sizeof(out->magic));
    out->frequency = frequency.QuadPart;
    out->stride = sizeof(Frame);
    out->capacity = kFrames;
    return out;
}

bool Supported(const ExtenderInterfaceHead* api) {
    constexpr UInt8 call[] = {0x8b, 0xcd, 0xe8, 0x77, 0xf5, 0xff, 0xff, 0x38, 0x1d, 0xa7, 0x4f, 0xb3, 0x00};
    constexpr UInt8 swap[] = {0x81, 0xec, 0x0c, 0x01, 0x00, 0x00};
    constexpr UInt8 menu[] = {0x6a, 0x01, 0x6a, 0x00, 0xe8, 0xf7, 0x91, 0x00, 0x00};
    char enabled[2]{};
    return api && !api->isEditor && api->oblivionVersion == kOblivionVersion_1_2_416 &&
           GetEnvironmentVariableA("OBVR_HARNESS", nullptr, 0) &&
           GetEnvironmentVariableA("OBNG_FRAME_TRACE", enabled, sizeof(enabled)) == 1 && enabled[0] == '1' &&
           reinterpret_cast<UInt32>(GetModuleHandleA(nullptr)) == 0x00400000 &&
           Verify(kCall - 2, call, sizeof(call)) && Verify(kSwap, swap, sizeof(swap)) &&
#ifdef OBNG_FRAME_SCENE
           obng::bench::scene::Supported(Verify) &&
#endif
           Verify(kMenu, menu, sizeof(menu));
}
}  // namespace

extern "C" __declspec(dllexport) bool OBSEPlugin_Query(const obng::plugin::ExtenderInterfaceHead* api,
                                                      obng::plugin::PluginInfo* info) {
    *info = {obng::plugin::kInfoVersion, "OBNGFrames", 1};
    return Supported(api);
}

extern "C" __declspec(dllexport) bool OBSEPlugin_Load(const obng::plugin::ExtenderInterfaceHead* api) {
    if (!Supported(api) || trace) return false;
    UInt8 code[5];
    obng::plugin::CodeWriter patch(code, sizeof(code), kCall);
    patch.CallRelative(reinterpret_cast<UInt32>(&Observe));
    if (patch.Overflowed() || patch.Size() != sizeof(code)) return false;
    trace = Open();
    if (!trace) return false;
#ifdef OBNG_FRAME_GRASS
    if (trace->frequency != 10000000 || !classicgrass::open()) return false;
#endif
    if (obng::plugin::SafeWrite(kCall, code, sizeof(code))) return true;
    UnmapViewOfFile(trace);
    trace = nullptr;
    return false;
}
