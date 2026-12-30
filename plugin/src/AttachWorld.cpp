#include "AttachWorld.h"
#include <windows.h>
#include <atomic>
#include "engine/scene/AttachWorld.h"
#include "CodeWriter.h"
#include "Memory.h"

namespace obng::plugin::attach_world {
namespace aw = engine::scene::attach_world;
namespace su = engine::scene::scene_update;
namespace eng = su::engine;
using aw::Handle;
using aw::Word;
bool enabled{};
namespace {
using Update = void(__thiscall*)(Handle, Word, Word);
LogFn report{};
bool compare{};
std::atomic<Word> cells{}, composed{}, collisions{}, fallback{}, other{}, mismatches{};

// Steam 1.2.0416. TESObjectCELL::AttachToWorld (0x004D63A0,
// LightAttachSpreadLogic.h) and buffered AttachModels (0x004D5BD0,
// scene-update.md) both call Update(0, false). The reference site at
// 0x004DC207 is already owned and checked by AttachBoundReuse.
struct Site {
    Word address;
    UInt8 call[5];
};
constexpr Site first{0x004D643E, {0xe8,0x2d,0x0f,0x23,0x00}};
constexpr Site buffered{0x004D5C1D, {0xe8,0x4e,0x17,0x23,0x00}};

template<unsigned N>
bool At(Word address, const UInt8 (&bytes)[N]) {
    return Verify(address, bytes, N);
}

bool Compatible() {
    return At(first.address, first.call) && At(buffered.address, buffered.call) &&
           At(eng::kNiAVObjectUpdateAddress, {0xd9,0x44,0x24,0x04,0x56,0x8b,0xf1}) &&
           At(su::kNiNodeUpdateDownwardPass, {0x53,0x8b,0x5c,0x24,0x0c,0x84,0xdb}) &&
           At(su::kNiAVObjectUpdateDownwardPass, {0x80,0x7c,0x24,0x08,0x00,0x56}) &&
           At(su::kNiAVObjectUpdateWorldData, {0x83,0xec,0x34,0x53,0x8b,0xd9}) &&
           At(0x0053D7A0, {0x83,0xec,0x3c,0x8b,0x44,0x24,0x44}) &&
           At(0x007100A0, {0x8b,0x54,0x24,0x08,0xd9,0x02}) &&
           At(0x007101F0, {0x8b,0x54,0x24,0x08,0xd9,0x41,0x04});
}

void Down(Handle root, bool cell) {
    aw::native::Port port;
    aw::Totals t;
    if (compare) aw::Down<true>(port, root, 0, t);
    else aw::Down<false>(port, root, 0, t);
    if (!compare && !cell) return;
    if (cell) cells.fetch_add(1, std::memory_order_relaxed);
    composed.fetch_add(t.composed, std::memory_order_relaxed);
    collisions.fetch_add(t.collisions, std::memory_order_relaxed);
    fallback.fetch_add(t.fallback, std::memory_order_relaxed);
    other.fetch_add(t.other, std::memory_order_relaxed);
    if (t.mismatches) mismatches.fetch_add(t.mismatches, std::memory_order_relaxed);
}

void __fastcall Cell(Handle root, void*, Word time, Word flag) {
    if (!enabled || time || flag) {
        reinterpret_cast<Update>(eng::kNiAVObjectUpdateAddress)(root, time, flag);
        return;
    }
    Down(root, true);
    eng::UpdateUpwardFrom(root);
}

bool Redirect(const Site& site) {
    UInt8 bytes[sizeof(site.call)];
    CodeWriter code(bytes, sizeof(bytes), site.address);
    code.CallRelative(reinterpret_cast<UInt32>(&Cell));
    return !code.Overflowed() && code.Size() == sizeof(bytes) && SafeWrite(site.address, bytes, sizeof(bytes));
}
}  // namespace

void ReferenceDown(UInt32 root) { Down(root, false); }

void Install(const char* iniPath, LogFn log) {
    const auto mode = GetPrivateProfileIntA("Route", "AttachWorld", 0, iniPath);
    if (!mode || report) return;
    if (mode > 2 || GetPrivateProfileIntA("Route", "AttachBoundBatch", 0, iniPath) == 2 || !Compatible()) {
        log("AttachWorld: off, unsupported mode, delayed bounds or changed scene code");
        return;
    }
    if (!Redirect(first)) {
        log("AttachWorld: off, first call unchanged");
        return;
    }
    if (!Redirect(buffered)) {
        const bool restored = SafeWrite(first.address, first.call, sizeof(first.call));
        log("AttachWorld: off, second redirect failed, first restored %u", unsigned(restored));
        return;
    }
    compare = mode == 1;
    report = log;
    enabled = true;
    report("AttachWorld: mode %u", mode);
}

void Summary() {
    if (!enabled) return;
    report("AttachWorld: cells %u composed %u collisions %u fallback %u other %u mismatches %u",
           cells.load(), composed.load(), collisions.load(), fallback.load(), other.load(), mismatches.load());
}
}  // namespace obng::plugin::attach_world
