#include "Lighting30ShadowBias.h"

#include <windows.h>

#include "Memory.h"
#include "engine/render/Lighting30ShadowBiasLogic.h"

namespace obng::plugin {

namespace {

namespace bias = obng::engine::render::lighting30_shadow_bias;

LogFn g_log = nullptr;
bool g_on = false;

}  // namespace

void InstallLighting30ShadowBias(const char* iniPath, LogFn log, bool kindsOn) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	g_log = log;
	g_on = bias::On(static_cast<int>(GetPrivateProfileIntA("Probe", "Lighting30ShadowBias", bias::Shipped(), iniPath)), kindsOn);
	if (kindsOn && !g_on) {
		log("Probe: Lighting30 shadow bias - off: an actor's shadow on one-pass geometry begins twenty times as far from what casts it as the game's");
	}
}

void GiveGameShadowBias(const char* name, UInt32 code, const std::uint32_t* tokens, std::size_t count) {
	if (!g_on) {
		return;
	}
	const bias::Found found = bias::FindBias(tokens, count);
	if (found.outcome == bias::Outcome::kSeveral) {
		g_log("Probe: Lighting30 shadow bias - %s defines the value more than once; left as it is", name);
	}
	if (found.outcome != bias::Outcome::kFix) {
		return;
	}
	const std::uint32_t value = bias::kGameBias;
	const bool written = SafeWrite(code + static_cast<UInt32>(found.at) * 4, &value, sizeof(value));
	g_log("Probe: Lighting30 shadow bias - %s %s", name,
	      written ? "compares with -1/5120 of the light's radius as the game's own shadow programs do, not with -1/256" : "could not be changed; left as it is");
}

}  // namespace obng::plugin
