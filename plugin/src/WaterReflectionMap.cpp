#include "WaterReflectionMap.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "Memory.h"
#include "StepHooks.h"
#include "WaterReflectionMapLogic.h"

namespace obng::plugin {
namespace {

namespace wm = water_map;

LogFn g_log = nullptr;
UInt32 g_wanted = 0;
bool g_done = false;

void Step() {
	if (g_done) {
		return;
	}
	g_done = true;
	std::uint8_t site[sizeof(wm::kSiteBytes)];
	std::memcpy(site, reinterpret_cast<const void*>(static_cast<std::uintptr_t>(wm::kSite)), sizeof(site));
	UInt32 there = 0;
	std::memcpy(&there, site + wm::kSizeOffset, sizeof(there));
	switch (wm::Decide(g_wanted, site)) {
		case wm::Action::kPatch:
			if (SafeWrite(wm::kSizeAt, &g_wanted, sizeof(g_wanted))) {
				g_log("Fix: WaterReflectionMapSize, water reflections at %u x %u (the game's own: %u)", g_wanted, g_wanted, wm::kEngineSize);
			} else {
				g_log("Fix: WaterReflectionMapSize off, could not write the size at 0x%08X", wm::kSizeAt);
			}
			break;
		case wm::Action::kOthersSize:
			g_log("Fix: WaterReflectionMapSize off, another plugin has set the water reflections to %u", there);
			break;
		case wm::Action::kUnknownCode:
			g_log("Fix: WaterReflectionMapSize off, the code at 0x%08X has changed", wm::kSite);
			break;
		case wm::Action::kKeep:
		case wm::Action::kNotASize:
			break;  // answered at the install
	}
}

}  // namespace

void InstallWaterReflectionMap(const char* iniPath, LogFn log) {
	if (iniPath == nullptr || g_log != nullptr) {
		return;
	}
	g_wanted = GetPrivateProfileIntA("Fix", "WaterReflectionMapSize", wm::kDefaultSize, iniPath);
	switch (wm::Decide(g_wanted, wm::kSiteBytes)) {
		case wm::Action::kPatch:
			break;
		case wm::Action::kNotASize:
			log("Fix: WaterReflectionMapSize off, %u is not 256, 512, 1024, 2048 or 4096", g_wanted);
			return;
		default:
			return;
	}
	g_log = log;
	if (!AddStepHook(&Step, "the water reflections' size", log)) {
		log("Fix: WaterReflectionMapSize off, no step hook");
	}
}

}  // namespace obng::plugin
