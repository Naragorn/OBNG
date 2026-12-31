#include "StepHooks.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "HangWatch.h"
#include "Memory.h"
#include "StepCallLogic.h"

namespace obng::plugin {

namespace {

namespace sc = step_call;

constexpr unsigned kMaxHooks = 24;  // 8 until 2026-12-09: the ninth hook (the hitch watch beside two new routes and a probe) found no place

using StepFn = void(__thiscall*)(void* main);

StepHook g_hooks[kMaxHooks] = {};
unsigned g_count = 0;
StepHook g_pacer = nullptr;
UInt32 g_step = sc::kUpdateStep;  // or the function another plugin has put in its place
bool g_patched = false;

void __fastcall Step(void* main, void*) {
	for (unsigned i = 0; i < g_count; ++i) {
		g_hooks[i]();
	}
	reinterpret_cast<StepFn>(g_step)(main);
	if (g_pacer != nullptr) {
		g_pacer();
	}
}

bool Executable(UInt32 address) {
	constexpr DWORD kExecutable = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
	MEMORY_BASIC_INFORMATION info;
	return VirtualQuery(reinterpret_cast<const void*>(static_cast<std::uintptr_t>(address)), &info, sizeof(info)) != 0 && info.State == MEM_COMMIT &&
	       (info.Protect & kExecutable) != 0;
}

bool Patch(LogFn log) {
	UInt8 site[sc::kSize];
	std::memcpy(site, reinterpret_cast<const void*>(static_cast<std::uintptr_t>(sc::kSite)), sizeof(site));
	const sc::Found found = sc::Read(site);
	if (found.kind == sc::Kind::kNotACall || !Executable(found.target)) {
		log("Step hooks: no call at %08X that OBNG knows; no per-step work", sc::kSite);
		return false;
	}
	UInt8 patch[sc::kSize] = {0xE8};
	const UInt32 rel = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&Step)) - (sc::kSite + sc::kSize);
	std::memcpy(patch + 1, &rel, 4);
	g_step = found.target;
	if (!SafeWrite(sc::kSite, patch, sizeof(patch))) {
		log("Step hooks: the call at %08X could not be written; no per-step work", sc::kSite);
		return false;
	}
	g_patched = true;
	if (found.kind == sc::Kind::kOthers) {
		char who[MAX_PATH + 16] = "code of no module";
		DescribeCodeAddress(found.target, who, sizeof(who));
		log("Step hooks: another plugin was at %08X first (%08X, %s); it is called behind OBNG's work", sc::kSite, found.target, who);
	}
	return true;
}

}  // namespace

bool AddStepHook(StepHook hook, const char* name, LogFn log) {
	if (hook == nullptr || g_count >= kMaxHooks || (!g_patched && !Patch(log))) {
		return false;
	}
	g_hooks[g_count++] = hook;  // installs run before the game's first step, on the loading thread: no step reads this yet
	log("Step hooks: %s runs before every update step (hook %u)", name, g_count);
	return true;
}

bool SetStepPacer(StepHook pacer, const char* name, LogFn log) {
	if (pacer == nullptr || g_pacer != nullptr || (!g_patched && !Patch(log))) {
		return false;
	}
	g_pacer = pacer;
	log("Step hooks: %s runs after every update step", name);
	return true;
}

}  // namespace obng::plugin
