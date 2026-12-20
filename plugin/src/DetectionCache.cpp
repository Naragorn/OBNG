#include "DetectionProbe.h"

#include <windows.h>
#include <intrin.h>
#include <atomic>
#include <cstring>

#include "Memory.h"
#include "StepHooks.h"
#include "engine/world/DetectionCache.h"

namespace obng::plugin {
namespace {
namespace dc = obng::engine::detection;
using Id = UInt32;
static_assert(sizeof(void*) == sizeof(Id));

// Read in the slot's EXE (12ce4840), independently named by tes4decomp HighProcess.cpp
// at lines 504, 518, 1647, 1961, 4570, 7700 and 10658. See knowledge/actor-frame-map.md.
void *lookup, *run, *removeActor, *copy, *load, *resolve, *destroy;
dc::PassCache<Id> cache;
dc::Mode mode = dc::Mode::Off;
LogFn logger;
std::atomic<DWORD> mainThread{0};
std::atomic<bool> interrupted{false};

bool Main() {
	return GetCurrentThreadId() == mainThread.load(std::memory_order_relaxed);
}

void Step() {
	mainThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
	cache.End();
	interrupted.store(false, std::memory_order_relaxed);
	static ULONGLONG next = 0, reported = 0;
	const auto now = GetTickCount64();
	if (lookup && (now >= next || cache.stats.wrong != reported)) {
		reported = cache.stats.wrong;
		next = now + 2000;
		logger("DetectionCache mode=%d searches=%llu reused=%llu wrong=%llu",
		       static_cast<int>(mode), cache.stats.searches, cache.stats.reused, cache.stats.wrong);
	}
}

// A different thread cannot touch the main thread's cache. Stop reuse for this step.
void Interrupt() {
	if (Main()) {
		cache.End();
	} else {
		interrupted.store(true, std::memory_order_release);
	}
}

template <void** Original, class... Args>
void __fastcall Invalidate(void* self, void*, Args... args) {
	Interrupt();
	reinterpret_cast<void(__thiscall*)(void*, Args...)>(*Original)(self, args...);
	Interrupt();
}

bool __fastcall Run(void* self, void*, Id actor) {
	const bool main = Main();
	if (main) {
		cache.Begin(reinterpret_cast<Id>(self), mode);
	}
	bool result = reinterpret_cast<bool(__thiscall*)(void*, Id)>(run)(self, actor);
	if (main) {
		cache.End();
	}
	return result;
}

Id Word(Id address) {
	Id value;
	std::memcpy(&value, reinterpret_cast<const void*>(address), sizeof(value));
	return value;
}

// Only the three known callers in the observer/target sequence can participate.
// Refresh the first target query even if present. Unknown calls discard all entries.
dc::Use Caller(Id pc) {
	switch (pc) {
		case 0x005F658F: return dc::Use::Seed;
		case 0x006409C7: return dc::Use::Reuse;
		case 0x00631BF4: return dc::Use::Insert;
		default: return dc::Use::Bypass;
	}
}

Id __fastcall Lookup(void* self, void*, Id actor) {
	auto original = [&] { return reinterpret_cast<Id(__thiscall*)(void*, Id)>(lookup)(self, actor); };
	if (!Main()) {
		interrupted.store(true, std::memory_order_release);
		return original();
	}
	if (!cache.Active() || interrupted.load(std::memory_order_acquire)) {
		return original();
	}
	const Id owner = reinterpret_cast<Id>(self);
	const Id list = Word(owner + 0x18C);
	const auto use = Caller(reinterpret_cast<Id>(_ReturnAddress()));
	return cache.Lookup(owner, list, list ? Word(list) : 0, actor, use, original);
}

struct Hook {
	const char* name;
	Id address;
	UInt8 bytes[8];
	Id length;
	const void* replacement;
	void** trampoline;
};

bool Install(LogFn log) {
	// All prefixes end on whole instructions. Install the lookup last. A refused
	// guard leaves the game on the original search even after a partial install.
	const Hook hooks[] = {
		{"RemoveDetectionActor", 0x00631C80, {0x8B, 0x89, 0x8C, 1, 0, 0}, 6,
		 reinterpret_cast<const void*>(&Invalidate<&removeActor, Id>), &removeActor},
		{"HighCopy", 0x006299F0, {0x53, 0x8B, 0x5C, 0x24, 8}, 5,
		 reinterpret_cast<const void*>(&Invalidate<&copy, Id>), &copy},
		{"InitLoadGame (high)", 0x00632C30, {0x8B, 0x44, 0x24, 12, 0x8B, 0x54, 0x24, 4}, 8,
		 reinterpret_cast<const void*>(&Invalidate<&resolve, Id, Id, Id>), &resolve},
		{"LoadGame (high)", 0x0063ED20, {0x83, 0xEC, 0x28, 0x8B, 0x44, 0x24, 0x34}, 7,
		 reinterpret_cast<const void*>(&Invalidate<&load, Id, Id, Id>), &load},
		{"~HighProcess", 0x00634A30, {0x6A, 0xFF, 0x68, 0xB6, 0x36, 0x9C, 0}, 7,
		 reinterpret_cast<const void*>(&Invalidate<&destroy>), &destroy},
		{"RunDetection", 0x006411E0, {0x6A, 0xFF, 0x68, 0x9C, 0x37, 0x9C, 0}, 7,
		 reinterpret_cast<const void*>(&Run), &run},
		{"GetDetectionState", 0x00631C50, {0x8B, 0x89, 0x8C, 1, 0, 0}, 6,
		 reinterpret_cast<const void*>(&Lookup), &lookup},
	};
	for (const auto& h : hooks) {
		if (!Verify(h.address, h.bytes, h.length)) {
			log("DetectionCache refused at %s (%08X)", h.name, h.address);
			return false;
		}
	}
	if (!AddStepHook(Step, "detection cache", log)) {
		return false;
	}
	for (const auto& h : hooks) {
		if (!InstallEntryDetour(h.name, h.address, h.bytes, h.length, h.replacement, h.trampoline, log,
		                        mode == dc::Mode::Check ? DetourRole::Shadow : DetourRole::Route)) {
			return false;
		}
	}
	return true;
}
}  // namespace

void InstallDetectionCache(const char* iniPath, LogFn log) {
	mode = dc::ModeOf(GetPrivateProfileIntA("Route", "DetectionCache", 0, iniPath));
	if (mode == dc::Mode::Off) {
		return;
	}
	logger = log;
	if (!Install(log)) {
		mode = dc::Mode::Off;
		log("DetectionCache off, required hooks unavailable");
	}
}
}  // namespace obng::plugin
