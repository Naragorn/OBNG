#include "PropertyArray.h"

#include <windows.h>
#include <atomic>
#include <cstring>

#include "CodeWriter.h"
#include "Memory.h"
#include "engine/scene/PropertyArrayLogic.h"

namespace obng::plugin::property_array {
namespace {
namespace pa = engine::scene::property_array;
using pa::Word;
using pa::Slots;
using InitFn = void(__stdcall*)(Word, Word, Word, Word, Word);
using DropFn = void(__stdcall*)(Word, Word, Word, Word);

// Steam 1.2.0416, NiPropertyState copy 0x00731620 and destructor
// 0x00731700. The default constructor at 0x007319E0 independently
// confirms the ten elements at +8, their stride and both callbacks.
// Patch only two calls, never the shared CRT array helpers.
constexpr Word kInitialize = 0x00984BCF, kRelease = 0x0098124F;
constexpr Word kClear = 0x007C88A0, kDrop = 0x007016A0;
struct Site {
    Word address;
    UInt8 code[5];
};
constexpr Site copy{0x0073167D, {0xe8,0x4d,0x35,0x25,0x00}};
constexpr Site release{0x00731783, {0xe8,0xc7,0xfa,0x24,0x00}};

LogFn report{};
bool compare{};
std::atomic<Word> initialized{}, skipped{}, fallback{}, differences{};

template<unsigned N>
bool Same(Word address, const UInt8 (&bytes)[N]) {
    return std::memcmp(reinterpret_cast<const void*>(address), bytes, N) == 0;
}

bool OriginalInit() {
    return Same(kInitialize, {0x6a,0x10,0x68,0x78,0xfa,0xaf,0x00}) &&
           Same(kClear, {0xc7,0x01,0,0,0,0,0xc3});
}

bool OriginalRelease() {
    // All eligible slots take the null branch directly to pop esi, ret.
    return Same(kRelease, {0x6a,0x0c,0x68,0x60,0xf8,0xaf,0x00}) &&
           Same(kDrop, {0x56,0x8b,0x31,0x85,0xf6,0x74,0x1c}) && Same(kDrop+0x23, {0x5e,0xc3});
}

struct Array {
    Word address, stride, count, drop;
    bool Known() const {
        return report && address && pa::Shape(stride, count) && drop == kDrop && OriginalRelease();
    }
    Slots Read() const {
        Slots s;
        std::memcpy(&s, reinterpret_cast<const void*>(address), sizeof(s));
        return s;
    }
    void Write(const Slots& s) const {
        std::memcpy(reinterpret_cast<void*>(address), &s, sizeof(s));
    }
    void Original() const { reinterpret_cast<DropFn>(kRelease)(address, stride, count, drop); }
};

struct Init : Array {
    Word clear;
    void Original() const { reinterpret_cast<InitFn>(kInitialize)(address, stride, count, clear, drop); }
};

void Record(pa::Result action, std::atomic<Word>& hits) {
    // Report first use only during timing. Never increment a shared
    // counter on every object outside diagnostic mode.
    if (action == pa::Result::Original) {
        if (compare) fallback.fetch_add(1, std::memory_order_relaxed);
    } else if (action == pa::Result::Routed) {
        if (!hits.load(std::memory_order_relaxed)) hits.store(1, std::memory_order_relaxed);
    } else {
        hits.fetch_add(1, std::memory_order_relaxed);
        if (action == pa::Result::Mismatch) differences.fetch_add(1, std::memory_order_relaxed);
    }
}

void __stdcall Construct(Word address, Word stride, Word count, Word clear, Word drop) {
    Init p{{address, stride, count, drop}, clear};
    const bool known = clear == kClear && p.Known() && OriginalInit();
    Record(pa::Apply<true>(p, known, compare), initialized);
}

void __stdcall Release(Word address, Word stride, Word count, Word drop) {
    Array p{address, stride, count, drop};
    Record(pa::Apply<false>(p, p.Known(), compare), skipped);
}

bool Redirect(const Site& site, Word target) {
    UInt8 bytes[sizeof(site.code)];
    CodeWriter code(bytes, sizeof(bytes), site.address);
    code.CallRelative(target);
    return !code.Overflowed() && code.Size() == sizeof(bytes) && SafeWrite(site.address, bytes, sizeof(bytes));
}
}  // namespace

void Install(const char* iniPath, LogFn log) {
    const auto mode = GetPrivateProfileIntA("Route", "PropertyArray", 0, iniPath);
    if (!mode || report) return;
    if (mode > 2 || !Same(copy.address, copy.code) || !Same(release.address, release.code) ||
        !OriginalInit() || !OriginalRelease()) {
        log("PropertyArray: off, unsupported mode or changed code");
        return;
    }
    if (!Redirect(copy, reinterpret_cast<Word>(&Construct))) {
        log("PropertyArray: off, copy call unchanged");
        return;
    }
    if (!Redirect(release, reinterpret_cast<Word>(&Release))) {
        const auto restored = SafeWrite(copy.address, copy.code, sizeof(copy.code));
        log("PropertyArray: off, release redirect failed, copy restored %u", unsigned(restored));
        return;
    }
    compare = mode == 1;
    report = log;
    report("PropertyArray: mode %u", mode);
}

void Summary() {
    if (!report) return;
    report("PropertyArray: init %u empty %u fallback %u mismatches %u",
           initialized.load(), skipped.load(), fallback.load(), differences.load());
}
}  // namespace obng::plugin::property_array
