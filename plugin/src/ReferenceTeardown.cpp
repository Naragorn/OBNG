// The end of every reference: see ReferenceTeardown.h.
#include "ReferenceTeardown.h"

#include <cstdint>

#include "Types.h"

namespace obng::plugin {

namespace {

// Read 2026-12-07: push -1; push 0x009B5C1E (the frame's handler) - whole instructions, nothing relative. A plain
// thiscall: no arguments, a plain ret (the deleting destructor frees the memory after it returns).
constexpr UInt32 kDestructor = 0x004E2920;
constexpr UInt8 kDestructorBytes[] = {0x6A, 0xFF, 0x68, 0x1E, 0x5C, 0x9B, 0x00};

using DestructorFn = void(__fastcall*)(void* reference, void* edx);

constexpr int kMostHooks = 4;
ReferenceTeardownHook g_hooks[kMostHooks] = {};
volatile int g_hookCount = 0;
DestructorFn g_original = nullptr;
bool g_installed = false;

void __fastcall Destructor(void* reference, void* edx) {
	g_original(reference, edx);
	const UInt32 handle = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(reference));
	const int n = g_hookCount;
	for (int i = 0; i < n; ++i) {
		g_hooks[i](handle);
	}
}

}  // namespace

bool AddReferenceTeardownHook(ReferenceTeardownHook hook, const char* name, LogFn log) {
	if (hook == nullptr || g_hookCount == kMostHooks) {
		log("Fix: the reference teardown has no room for %s", name);
		return false;
	}
	if (!g_installed) {
		g_installed = InstallEntryDetour("~TESObjectREFR 0x004E2920 (the reference teardown)", kDestructor, kDestructorBytes, sizeof(kDestructorBytes),
		                                 reinterpret_cast<const void*>(&Destructor), reinterpret_cast<void**>(&g_original), log, DetourRole::Route);
		if (!g_installed) {
			return false;
		}
	}
	// Plugin load, before the game runs: no destructor reads the list while it grows.
	g_hooks[g_hookCount] = hook;
	g_hookCount = g_hookCount + 1;
	log("Fix: %s runs after every reference's destructor", name);
	return true;
}

}  // namespace obng::plugin
